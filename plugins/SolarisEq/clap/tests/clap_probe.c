#define _POSIX_C_SOURCE 200809L
#include "../native/clap_minimal.h"
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct { const clap_event_header_t *event; } input_context_t;
typedef struct { unsigned char data[256]; size_t size; size_t position; size_t chunk; } memory_stream_t;

static void host_noop(const clap_host_t *host) { (void)host; }
static const void *host_extension(const clap_host_t *host, const char *id) { (void)host; (void)id; return NULL; }
static uint32_t input_size(const clap_input_events_t *list) { input_context_t *context = (input_context_t *)list->ctx; return context && context->event ? 1u : 0u; }
static const clap_event_header_t *input_get(const clap_input_events_t *list, uint32_t index) { input_context_t *context = (input_context_t *)list->ctx; return context && context->event && index == 0u ? context->event : NULL; }
static int64_t write_stream(const clap_ostream_t *stream, const void *data, uint64_t size) {
    memory_stream_t *memory = stream->ctx;
    if (!memory || memory->size > sizeof(memory->data)) return -1;
    if (memory->chunk && size > memory->chunk) size = memory->chunk;
    if (size > sizeof(memory->data) - memory->size) return -1;
    memcpy(memory->data + memory->size, data, (size_t)size);
    memory->size += (size_t)size;
    return (int64_t)size;
}
static int64_t read_stream(const clap_istream_t *stream, void *data, uint64_t size) {
    memory_stream_t *memory = stream->ctx;
    if (!memory || memory->position >= memory->size) return 0;
    if (size > memory->size - memory->position) size = memory->size - memory->position;
    if (memory->chunk && size > memory->chunk) size = memory->chunk;
    memcpy(data, memory->data + memory->position, (size_t)size);
    memory->position += (size_t)size;
    return (int64_t)size;
}
static void set_parameter(const clap_plugin_t *plugin, const clap_plugin_params_t *params,
                          clap_id id, double value) {
    clap_event_param_value_t event = {0};
    event.header.size = sizeof(event);
    event.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
    event.header.type = CLAP_EVENT_PARAM_VALUE;
    event.param_id = id; event.value = value;
    event.note_id = event.port_index = event.channel = event.key = -1;
    input_context_t context = {&event.header};
    clap_input_events_t events = {&context, input_size, input_get};
    params->flush(plugin, &events, NULL);
}
static bool values_match(const clap_plugin_t *plugin, const clap_plugin_params_t *params,
                         const double expected[15]) {
    for (clap_id id = 1; id <= 15; ++id) {
        double actual = NAN;
        if (!params->get_value(plugin, id, &actual) || actual != expected[id - 1]) return false;
    }
    return true;
}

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
    float baseline_left[Frames], baseline_right[Frames];
    memcpy(baseline_left, output_left, sizeof(baseline_left));
    memcpy(baseline_right, output_right, sizeof(baseline_right));

    clap_event_param_value_t event; memset(&event, 0, sizeof(event)); event.header.size = sizeof(event); event.header.time = Frames / 2u; event.header.space_id = CLAP_CORE_EVENT_SPACE_ID; event.header.type = CLAP_EVENT_PARAM_VALUE; event.param_id = 4u; event.note_id = -1; event.port_index = -1; event.channel = -1; event.key = -1; event.value = 12.0;
    input_context_t context = {&event.header}; clap_input_events_t events = {&context, input_size, input_get}; process.in_events = &events;
    plugin->reset(plugin); if (plugin->process(plugin, &process) != CLAP_PROCESS_CONTINUE) return 11;
    double applied = 0.0; if (!parameters->get_value(plugin, 4u, &applied) || fabs(applied - 12.0) > 1.0e-9) return 12;
    double changed = 0.0;
    for (int i = 0; i < Frames; ++i) {
        if (!isfinite(output_left[i]) || !isfinite(output_right[i])) return 15;
        double difference = fabs(output_left[i] - baseline_left[i]) + fabs(output_right[i] - baseline_right[i]);
        if (i < Frames / 2 && difference > 1.0e-6) return 16;
        if (i >= Frames / 2) changed += difference;
    }
    if (changed < 1.0e-3) return 17;
    puts("automation=PASS unchanged-before-offset changed-after-offset");

    plugin->stop_processing(plugin);
    plugin->deactivate(plugin);
    double saved[15], mutated[15];
    for (uint32_t i = 0; i < 15; ++i) {
        clap_param_info_t info;
        if (!parameters->get_info(plugin, i, &info) || !parameters->get_value(plugin, i + 1, &saved[i])) return 18;
        mutated[i] = info.min_value;
    }

    memory_stream_t memory = {0}; memory.chunk = 3;
    clap_ostream_t output_stream = {&memory, write_stream};
    if (!state->save(plugin, &output_stream) || memory.size != 132u) return 13;
    for (clap_id id = 1; id <= 15; ++id) set_parameter(plugin, parameters, id, mutated[id - 1]);
    if (!values_match(plugin, parameters, mutated)) return 19;
    for (size_t length = 0; length < memory.size; ++length) {
        memory_stream_t truncated = memory; truncated.size = length; truncated.position = 0;
        clap_istream_t bad_stream = {&truncated, read_stream};
        if (state->load(plugin, &bad_stream)) return 20;
        if (!values_match(plugin, parameters, mutated)) {
            fprintf(stderr, "rejected state mutated parameters at prefix=%zu\n", length);
            return 21;
        }
    }
    for (size_t field = 0; field < 3; ++field) {
        memory_stream_t corrupt = memory; corrupt.position = 0; corrupt.data[field * 4] ^= 0xff;
        clap_istream_t bad_stream = {&corrupt, read_stream};
        if (state->load(plugin, &bad_stream) || !values_match(plugin, parameters, mutated)) return 22;
    }
    memory.position = 0; clap_istream_t input_stream = {&memory, read_stream}; if (!state->load(plugin, &input_stream)) return 14;
    if (!values_match(plugin, parameters, saved)) return 23;
    memory_stream_t roundtrip = {0}; roundtrip.chunk = 1;
    clap_ostream_t roundtrip_stream = {&roundtrip, write_stream};
    if (!state->save(plugin, &roundtrip_stream) || roundtrip.size != memory.size ||
        memcmp(roundtrip.data, memory.data, memory.size) != 0) return 24;
    puts("state=PASS 132-truncated-prefixes 3-invalid-headers short-io restored-15-parameters byte-roundtrip");

    printf("plugin=%s parameters=15 audio_checksum=%.6f state_bytes=%zu\n", descriptor->name, checksum, memory.size);
    plugin->destroy(plugin); entry->deinit(); dlclose(library);
    puts("probe=PASS"); return 0;
}
