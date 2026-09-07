#define _POSIX_C_SOURCE 200809L
#include "../native/clap_minimal.h"
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct { const clap_event_header_t *event; } input_context_t;
typedef struct { unsigned char data[256]; size_t size; size_t position; } memory_stream_t;

static void host_noop(const clap_host_t *host) { (void)host; }
static const void *host_extension(const clap_host_t *host, const char *id) { (void)host; (void)id; return NULL; }
static uint32_t input_size(const clap_input_events_t *list) { input_context_t *context = (input_context_t *)list->ctx; return context && context->event ? 1u : 0u; }
static const clap_event_header_t *input_get(const clap_input_events_t *list, uint32_t index) { input_context_t *context = (input_context_t *)list->ctx; return context && context->event && index == 0u ? context->event : NULL; }
static int64_t write_stream(const clap_ostream_t *stream, const void *data, uint64_t size) { memory_stream_t *memory = stream->ctx; if (!memory || memory->size + size > sizeof(memory->data)) return -1; memcpy(memory->data + memory->size, data, (size_t)size); memory->size += (size_t)size; return (int64_t)size; }
static int64_t read_stream(const clap_istream_t *stream, void *data, uint64_t size) { memory_stream_t *memory = stream->ctx; if (!memory || memory->position + size > memory->size) return 0; memcpy(data, memory->data + memory->position, (size_t)size); memory->position += (size_t)size; return (int64_t)size; }

int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "usage: %s SolarisEq.clap\n", argv[0]); return 64; }
    void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!library) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 1; }
    const clap_plugin_entry_t *entry = (const void *)dlsym(library, "clap_entry");
    if (!entry || !entry->init(argv[1])) return 2;
    const clap_plugin_factory_t *factory = entry->get_factory(CLAP_PLUGIN_FACTORY_ID);
    if (!factory || factory->get_plugin_count(factory) != 1u) return 3;
    const clap_plugin_descriptor_t *descriptor = factory->get_plugin_descriptor(factory, 0u);
    if (!descriptor || strcmp(descriptor->id, "dev.taylorfrey.omega-native.solaris-eq") != 0) return 4;
    clap_host_t host = {CLAP_VERSION_INIT, NULL, "Solaris Probe", "Omega Native Plugins", "", "0.1.0", host_extension, host_noop, host_noop, host_noop};
    const clap_plugin_t *plugin = factory->create_plugin(factory, &host, descriptor->id);
    if (!plugin || !plugin->init(plugin)) return 5;
    const clap_plugin_params_t *parameters = plugin->get_extension(plugin, CLAP_EXT_PARAMS);
    const clap_plugin_state_t *state = plugin->get_extension(plugin, CLAP_EXT_STATE);
    const clap_plugin_audio_ports_t *ports = plugin->get_extension(plugin, CLAP_EXT_AUDIO_PORTS);
    if (!parameters || !state || !ports || parameters->count(plugin) != 15u || ports->count(plugin, true) != 1u || ports->count(plugin, false) != 1u) return 6;
    if (!plugin->activate(plugin, 48000.0, 1u, 512u) || !plugin->start_processing(plugin)) return 7;

    enum { Frames = 256 };
    float input_left[Frames], input_right[Frames], output_left[Frames], output_right[Frames];
    for (int i = 0; i < Frames; ++i) { input_left[i] = 0.2f * sinf((float)i * 0.09f); input_right[i] = 0.2f * sinf((float)i * 0.091f); output_left[i] = output_right[i] = 0.0f; }
    float *inputs[2] = {input_left, input_right}; float *outputs[2] = {output_left, output_right};
    clap_audio_buffer_t input_buffer = {inputs, NULL, 2u, 0u, 0u}; clap_audio_buffer_t output_buffer = {outputs, NULL, 2u, 0u, 0u};
    clap_process_t process = {0, Frames, NULL, &input_buffer, &output_buffer, 1u, 1u, NULL, NULL};
    if (plugin->process(plugin, &process) != CLAP_PROCESS_CONTINUE) return 8;
    double checksum = 0.0; for (int i = 0; i < Frames; ++i) { if (!isfinite(output_left[i]) || !isfinite(output_right[i])) return 9; checksum += fabs(output_left[i]) + fabs(output_right[i]); }
    if (checksum <= 1.0) return 10;

    clap_event_param_value_t event; memset(&event, 0, sizeof(event)); event.header.size = sizeof(event); event.header.time = Frames / 2u; event.header.space_id = CLAP_CORE_EVENT_SPACE_ID; event.header.type = CLAP_EVENT_PARAM_VALUE; event.param_id = 4u; event.note_id = -1; event.port_index = -1; event.channel = -1; event.key = -1; event.value = 12.0;
    input_context_t context = {&event.header}; clap_input_events_t events = {&context, input_size, input_get}; process.in_events = &events;
    plugin->reset(plugin); if (plugin->process(plugin, &process) != CLAP_PROCESS_CONTINUE) return 11;
    double applied = 0.0; if (!parameters->get_value(plugin, 4u, &applied) || fabs(applied - 12.0) > 1.0e-9) return 12;

    memory_stream_t memory = {0}; clap_ostream_t output_stream = {&memory, write_stream};
    if (!state->save(plugin, &output_stream) || memory.size != 132u) return 13;
    memory.position = 0; clap_istream_t input_stream = {&memory, read_stream}; if (!state->load(plugin, &input_stream)) return 14;

    printf("plugin=%s parameters=15 audio_checksum=%.6f state_bytes=%zu\n", descriptor->name, checksum, memory.size);
    plugin->stop_processing(plugin); plugin->deactivate(plugin); plugin->destroy(plugin); entry->deinit(); dlclose(library);
    puts("probe=PASS"); return 0;
}
