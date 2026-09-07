#include "clap_minimal.h"

#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int omega_solaris_eq_abi_version(void);
extern void *omega_solaris_eq_create(void);
extern void omega_solaris_eq_destroy(void *handle);
extern int omega_solaris_eq_activate(void *handle, double sample_rate);
extern void omega_solaris_eq_reset(void *handle);
extern void omega_solaris_eq_set_parameter(void *handle, int index, double value);
extern int omega_solaris_eq_process(void *handle, float *input_left, float *input_right,
                                    float *output_left, float *output_right, int frames);

enum { SOLARIS_PARAM_COUNT = 15 };

typedef struct param_spec {
    const char *name;
    const char *module;
    double minimum;
    double maximum;
    double default_value;
    const char *unit;
    uint32_t flags;
} param_spec_t;

typedef struct solaris_plugin {
    clap_plugin_t plugin;
    const clap_host_t *host;
    const clap_host_params_t *host_params;
    void *dsp;
    _Atomic double parameters[SOLARIS_PARAM_COUNT];
} solaris_plugin_t;

static const char *features[] = {"audio-effect", "equalizer", "mixing", "stereo", NULL};
static const clap_plugin_descriptor_t descriptor = {
    CLAP_VERSION_INIT,
    "dev.taylorfrey.omega-native.solaris-eq",
    "Omega Native · SOLARIS EQ",
    "Omega Native Plugins",
    "https://github.com/taylorfrey529-ai/omega-native-plugins",
    "https://github.com/taylorfrey529-ai/omega-native-plugins/tree/main/plugins/SolarisEq",
    "https://github.com/taylorfrey529-ai/omega-native-plugins/issues",
    "0.5.0",
    "Five-stage stereo parametric equalizer with Native AOT DSP.",
    features
};

static const param_spec_t specs[SOLARIS_PARAM_COUNT] = {
    {"Input", "Gain", -18.0, 18.0, 0.0, "dB", CLAP_PARAM_IS_AUTOMATABLE},
    {"High-pass", "Filters", 20.0, 500.0, 30.0, "Hz", CLAP_PARAM_IS_AUTOMATABLE},
    {"Low Frequency", "Low Shelf", 40.0, 400.0, 100.0, "Hz", CLAP_PARAM_IS_AUTOMATABLE},
    {"Low Gain", "Low Shelf", -18.0, 18.0, 0.0, "dB", CLAP_PARAM_IS_AUTOMATABLE},
    {"Low-mid Frequency", "Low-mid", 100.0, 4000.0, 400.0, "Hz", CLAP_PARAM_IS_AUTOMATABLE},
    {"Low-mid Gain", "Low-mid", -18.0, 18.0, 0.0, "dB", CLAP_PARAM_IS_AUTOMATABLE},
    {"Low-mid Q", "Low-mid", 0.2, 4.0, 0.8, "Q", CLAP_PARAM_IS_AUTOMATABLE},
    {"High-mid Frequency", "High-mid", 500.0, 12000.0, 2500.0, "Hz", CLAP_PARAM_IS_AUTOMATABLE},
    {"High-mid Gain", "High-mid", -18.0, 18.0, 0.0, "dB", CLAP_PARAM_IS_AUTOMATABLE},
    {"High-mid Q", "High-mid", 0.2, 4.0, 1.0, "Q", CLAP_PARAM_IS_AUTOMATABLE},
    {"High Frequency", "High Shelf", 2000.0, 18000.0, 8000.0, "Hz", CLAP_PARAM_IS_AUTOMATABLE},
    {"High Gain", "High Shelf", -18.0, 18.0, 0.0, "dB", CLAP_PARAM_IS_AUTOMATABLE},
    {"Output", "Gain", -18.0, 18.0, 0.0, "dB", CLAP_PARAM_IS_AUTOMATABLE},
    {"Mix", "Output", 0.0, 100.0, 100.0, "%", CLAP_PARAM_IS_AUTOMATABLE},
    {"Bypass", "Output", 0.0, 1.0, 0.0, "", CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_BYPASS}
};

static solaris_plugin_t *self(const clap_plugin_t *plugin) {
    return plugin ? (solaris_plugin_t *)plugin->plugin_data : NULL;
}

static double clamp_value(uint32_t index, double value) {
    const param_spec_t *spec = &specs[index];
    if (!isfinite(value)) return spec->default_value;
    if (value < spec->minimum) value = spec->minimum;
    if (value > spec->maximum) value = spec->maximum;
    if ((spec->flags & CLAP_PARAM_IS_STEPPED) != 0u) value = round(value);
    return value;
}

static void apply_parameter(solaris_plugin_t *plugin, uint32_t index, double value) {
    if (!plugin || index >= SOLARIS_PARAM_COUNT) return;
    value = clamp_value(index, value);
    atomic_store_explicit(&plugin->parameters[index], value, memory_order_relaxed);
    if (plugin->dsp) omega_solaris_eq_set_parameter(plugin->dsp, (int)index, value);
}

static bool id_to_index(clap_id id, uint32_t *index) {
    if (!index || id == 0u || id > SOLARIS_PARAM_COUNT) return false;
    *index = id - 1u;
    return true;
}

static void apply_event(solaris_plugin_t *plugin, const clap_event_header_t *header) {
    if (!plugin || !header || header->space_id != CLAP_CORE_EVENT_SPACE_ID ||
        header->type != CLAP_EVENT_PARAM_VALUE || header->size < sizeof(clap_event_param_value_t)) return;
    const clap_event_param_value_t *event = (const clap_event_param_value_t *)header;
    uint32_t index = 0;
    if (id_to_index(event->param_id, &index)) apply_parameter(plugin, index, event->value);
}

static bool plugin_init(const clap_plugin_t *plugin) {
    solaris_plugin_t *p = self(plugin);
    if (!p || !p->host) return false;
    if (p->host->get_extension)
        p->host_params = (const clap_host_params_t *)p->host->get_extension(p->host, CLAP_EXT_PARAMS);
    return omega_solaris_eq_abi_version() == 1;
}

static void plugin_destroy(const clap_plugin_t *plugin) {
    solaris_plugin_t *p = self(plugin);
    if (!p) return;
    if (p->dsp) omega_solaris_eq_destroy(p->dsp);
    free(p);
}

static bool plugin_activate(const clap_plugin_t *plugin, double sample_rate,
                            uint32_t min_frames_count, uint32_t max_frames_count) {
    (void)min_frames_count;
    (void)max_frames_count;
    solaris_plugin_t *p = self(plugin);
    if (!p || !p->dsp || !omega_solaris_eq_activate(p->dsp, sample_rate)) return false;
    for (uint32_t i = 0; i < SOLARIS_PARAM_COUNT; ++i)
        omega_solaris_eq_set_parameter(p->dsp, (int)i, atomic_load_explicit(&p->parameters[i], memory_order_relaxed));
    return true;
}

static void plugin_deactivate(const clap_plugin_t *plugin) { (void)plugin; }
static bool plugin_start_processing(const clap_plugin_t *plugin) { return self(plugin) != NULL; }
static void plugin_stop_processing(const clap_plugin_t *plugin) { (void)plugin; }
static void plugin_reset(const clap_plugin_t *plugin) {
    solaris_plugin_t *p = self(plugin);
    if (p && p->dsp) omega_solaris_eq_reset(p->dsp);
}

static bool process_range(solaris_plugin_t *p, const clap_process_t *process, uint32_t start, uint32_t end) {
    if (end <= start) return true;
    float **inputs = process->audio_inputs[0].data32;
    float **outputs = process->audio_outputs[0].data32;
    if (!inputs[0] || !inputs[1] || !outputs[0] || !outputs[1]) return false;
    return omega_solaris_eq_process(p->dsp, inputs[0] + start, inputs[1] + start,
                                    outputs[0] + start, outputs[1] + start, (int)(end - start)) != 0;
}

static clap_process_status plugin_process(const clap_plugin_t *plugin, const clap_process_t *process) {
    solaris_plugin_t *p = self(plugin);
    if (!p || !p->dsp || !process || process->audio_inputs_count < 1u || process->audio_outputs_count < 1u ||
        !process->audio_inputs || !process->audio_outputs || !process->audio_inputs[0].data32 ||
        !process->audio_outputs[0].data32 || process->audio_inputs[0].channel_count < 2u ||
        process->audio_outputs[0].channel_count < 2u) return CLAP_PROCESS_ERROR;

    uint32_t cursor = 0;
    if (process->in_events && process->in_events->size && process->in_events->get) {
        uint32_t count = process->in_events->size(process->in_events);
        for (uint32_t i = 0; i < count; ++i) {
            const clap_event_header_t *event = process->in_events->get(process->in_events, i);
            if (!event || event->time > process->frames_count) continue;
            if (event->time < cursor) continue;
            if (event->time > cursor && !process_range(p, process, cursor, event->time)) return CLAP_PROCESS_ERROR;
            apply_event(p, event);
            cursor = event->time;
        }
    }
    return process_range(p, process, cursor, process->frames_count) ? CLAP_PROCESS_CONTINUE : CLAP_PROCESS_ERROR;
}

static uint32_t audio_ports_count(const clap_plugin_t *plugin, bool is_input) {
    (void)plugin; (void)is_input; return 1u;
}
static bool audio_ports_get(const clap_plugin_t *plugin, uint32_t index, bool is_input, clap_audio_port_info_t *info) {
    (void)plugin;
    if (!info || index != 0u) return false;
    memset(info, 0, sizeof(*info));
    info->id = is_input ? 1u : 2u;
    info->flags = CLAP_AUDIO_PORT_IS_MAIN;
    info->channel_count = 2u;
    info->port_type = CLAP_PORT_STEREO;
    info->in_place_pair = is_input ? 2u : 1u;
    snprintf(info->name, sizeof(info->name), "%s", is_input ? "Stereo Input" : "Stereo Output");
    return true;
}
static const clap_plugin_audio_ports_t audio_ports_extension = {audio_ports_count, audio_ports_get};

static uint32_t params_count(const clap_plugin_t *plugin) { (void)plugin; return SOLARIS_PARAM_COUNT; }
static bool params_get_info(const clap_plugin_t *plugin, uint32_t index, clap_param_info_t *info) {
    (void)plugin;
    if (!info || index >= SOLARIS_PARAM_COUNT) return false;
    const param_spec_t *spec = &specs[index];
    memset(info, 0, sizeof(*info));
    info->id = index + 1u;
    info->flags = spec->flags;
    info->min_value = spec->minimum;
    info->max_value = spec->maximum;
    info->default_value = spec->default_value;
    snprintf(info->name, sizeof(info->name), "%s", spec->name);
    snprintf(info->module, sizeof(info->module), "%s", spec->module);
    return true;
}
static bool params_get_value(const clap_plugin_t *plugin, clap_id id, double *value) {
    solaris_plugin_t *p = self(plugin);
    uint32_t index = 0;
    if (!p || !value || !id_to_index(id, &index)) return false;
    *value = atomic_load_explicit(&p->parameters[index], memory_order_relaxed);
    return true;
}
static bool params_value_to_text(const clap_plugin_t *plugin, clap_id id, double value, char *buffer, uint32_t capacity) {
    (void)plugin;
    uint32_t index = 0;
    if (!buffer || capacity == 0u || !id_to_index(id, &index)) return false;
    value = clamp_value(index, value);
    if (specs[index].unit[0]) snprintf(buffer, capacity, "%.2f %s", value, specs[index].unit);
    else snprintf(buffer, capacity, "%.2f", value);
    return true;
}
static bool params_text_to_value(const clap_plugin_t *plugin, clap_id id, const char *text, double *value) {
    (void)plugin;
    uint32_t index = 0;
    if (!text || !value || !id_to_index(id, &index)) return false;
    char *end = NULL;
    double parsed = strtod(text, &end);
    if (end == text) return false;
    while (*end && isspace((unsigned char)*end)) ++end;
    if (*end && specs[index].unit[0] && strcmp(end, specs[index].unit) != 0) return false;
    *value = clamp_value(index, parsed);
    return true;
}
static void params_flush(const clap_plugin_t *plugin, const clap_input_events_t *input, const clap_output_events_t *output) {
    (void)output;
    solaris_plugin_t *p = self(plugin);
    if (!p || !input || !input->size || !input->get) return;
    uint32_t count = input->size(input);
    for (uint32_t i = 0; i < count; ++i) apply_event(p, input->get(input, i));
}
static const clap_plugin_params_t params_extension = {
    params_count, params_get_info, params_get_value, params_value_to_text, params_text_to_value, params_flush
};

static bool write_all(const clap_ostream_t *stream, const void *data, uint64_t size) {
    if (!stream || !stream->write) return false;
    const uint8_t *bytes = (const uint8_t *)data;
    uint64_t done = 0;
    while (done < size) { int64_t count = stream->write(stream, bytes + done, size - done); if (count <= 0) return false; done += (uint64_t)count; }
    return true;
}
static bool read_all(const clap_istream_t *stream, void *data, uint64_t size) {
    if (!stream || !stream->read) return false;
    uint8_t *bytes = (uint8_t *)data;
    uint64_t done = 0;
    while (done < size) { int64_t count = stream->read(stream, bytes + done, size - done); if (count <= 0) return false; done += (uint64_t)count; }
    return true;
}
static bool state_save(const clap_plugin_t *plugin, const clap_ostream_t *stream) {
    solaris_plugin_t *p = self(plugin);
    const uint32_t header[3] = {0x51454c53u, 1u, SOLARIS_PARAM_COUNT}; /* SLEQ */
    if (!p || !write_all(stream, header, sizeof(header))) return false;
    for (uint32_t i = 0; i < SOLARIS_PARAM_COUNT; ++i) {
        double value = atomic_load_explicit(&p->parameters[i], memory_order_relaxed);
        if (!write_all(stream, &value, sizeof(value))) return false;
    }
    return true;
}
static bool state_load(const clap_plugin_t *plugin, const clap_istream_t *stream) {
    solaris_plugin_t *p = self(plugin);
    uint32_t header[3] = {0};
    if (!p || !read_all(stream, header, sizeof(header)) || header[0] != 0x51454c53u || header[1] != 1u || header[2] != SOLARIS_PARAM_COUNT) return false;
    /* Stage the entire preset before changing either host-visible values or DSP.
       A failed/truncated stream must leave the current preset untouched. */
    double values[SOLARIS_PARAM_COUNT];
    if (!read_all(stream, values, sizeof(values))) return false;
    for (uint32_t i = 0; i < SOLARIS_PARAM_COUNT; ++i) apply_parameter(p, i, values[i]);
    if (p->host_params && p->host_params->rescan) p->host_params->rescan(p->host, CLAP_PARAM_RESCAN_VALUES);
    return true;
}
static const clap_plugin_state_t state_extension = {state_save, state_load};

static const void *plugin_get_extension(const clap_plugin_t *plugin, const char *id) {
    (void)plugin;
    if (!id) return NULL;
    if (strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0) return &audio_ports_extension;
    if (strcmp(id, CLAP_EXT_PARAMS) == 0) return &params_extension;
    if (strcmp(id, CLAP_EXT_STATE) == 0) return &state_extension;
    return NULL;
}
static void plugin_on_main_thread(const clap_plugin_t *plugin) { (void)plugin; }

static const clap_plugin_t *create_plugin(const clap_host_t *host) {
    if (!host) return NULL;
    solaris_plugin_t *p = (solaris_plugin_t *)calloc(1, sizeof(*p));
    if (!p) return NULL;
    p->host = host;
    p->dsp = omega_solaris_eq_create();
    if (!p->dsp) { free(p); return NULL; }
    for (uint32_t i = 0; i < SOLARIS_PARAM_COUNT; ++i) {
        atomic_init(&p->parameters[i], specs[i].default_value);
        omega_solaris_eq_set_parameter(p->dsp, (int)i, specs[i].default_value);
    }
    p->plugin.desc = &descriptor;
    p->plugin.plugin_data = p;
    p->plugin.init = plugin_init;
    p->plugin.destroy = plugin_destroy;
    p->plugin.activate = plugin_activate;
    p->plugin.deactivate = plugin_deactivate;
    p->plugin.start_processing = plugin_start_processing;
    p->plugin.stop_processing = plugin_stop_processing;
    p->plugin.reset = plugin_reset;
    p->plugin.process = plugin_process;
    p->plugin.get_extension = plugin_get_extension;
    p->plugin.on_main_thread = plugin_on_main_thread;
    return &p->plugin;
}

static uint32_t factory_count(const clap_plugin_factory_t *factory) { (void)factory; return 1u; }
static const clap_plugin_descriptor_t *factory_descriptor(const clap_plugin_factory_t *factory, uint32_t index) { (void)factory; return index == 0u ? &descriptor : NULL; }
static const clap_plugin_t *factory_create(const clap_plugin_factory_t *factory, const clap_host_t *host, const char *id) {
    (void)factory;
    return host && id && clap_version_is_compatible(host->clap_version) && strcmp(id, descriptor.id) == 0 ? create_plugin(host) : NULL;
}
static const clap_plugin_factory_t factory = {factory_count, factory_descriptor, factory_create};

static pthread_mutex_t entry_mutex = PTHREAD_MUTEX_INITIALIZER;
static int entry_references;
static bool entry_init(const char *path) { (void)path; pthread_mutex_lock(&entry_mutex); ++entry_references; pthread_mutex_unlock(&entry_mutex); return omega_solaris_eq_abi_version() == 1; }
static void entry_deinit(void) { pthread_mutex_lock(&entry_mutex); if (entry_references > 0) --entry_references; pthread_mutex_unlock(&entry_mutex); }
static const void *entry_get_factory(const char *id) { return id && strcmp(id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &factory : NULL; }

CLAP_EXPORT const clap_plugin_entry_t clap_entry = {CLAP_VERSION_INIT, entry_init, entry_deinit, entry_get_factory};
