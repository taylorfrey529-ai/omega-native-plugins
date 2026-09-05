#include "omega_fet76_internal.h"

#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int omega_fet76_abi_version(void);
extern void *omega_fet76_create(void);
extern void omega_fet76_destroy(void *handle);
extern int omega_fet76_activate(void *handle, double sample_rate);
extern void omega_fet76_reset(void *handle);
extern void omega_fet76_set_parameter(void *handle, int index, double value);
extern double omega_fet76_get_meter(void *handle, int index);
extern int omega_fet76_process(void *handle, float *input_left, float *input_right,
                               float *output_left, float *output_right, int frames);

enum { OMEGA_PARAM_COUNT = 7 };

enum {
    PARAM_INPUT = 0,
    PARAM_OUTPUT = 1,
    PARAM_ATTACK = 2,
    PARAM_RELEASE = 3,
    PARAM_RATIO = 4,
    PARAM_MIX = 5,
    PARAM_BYPASS = 6
};

static const char *features[] = {"audio-effect", "compressor", "mixing", "stereo", NULL};

static const clap_plugin_descriptor_t descriptor = {
    CLAP_VERSION_INIT,
    "dev.taylorfrey.omega-native.fet76",
    "Omega FET-76",
    "Omega Native Plugins",
    "https://github.com/taylorfrey529-ai/omega-native-plugins",
    "https://github.com/taylorfrey529-ai/omega-native-plugins/tree/main/plugins/OmegaFet76",
    "https://github.com/taylorfrey529-ai/omega-native-plugins/issues",
    "0.1.0",
    "Fast FET-style limiting amplifier with an original embedded X11 control surface.",
    features
};

static const omega_param_spec_t param_specs[OMEGA_PARAM_COUNT] = {
    {"Input", "Amplifier", -18.0, 30.0, 6.0, "dB", CLAP_PARAM_IS_AUTOMATABLE},
    {"Output", "Amplifier", -24.0, 24.0, 0.0, "dB", CLAP_PARAM_IS_AUTOMATABLE},
    {"Attack", "Timing", 0.02, 0.80, 0.20, "ms", CLAP_PARAM_IS_AUTOMATABLE},
    {"Release", "Timing", 50.0, 1100.0, 350.0, "ms", CLAP_PARAM_IS_AUTOMATABLE},
    {"Ratio", "Ratio", 0.0, 4.0, 0.0, "", CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_ENUM},
    {"Mix", "Output", 0.0, 100.0, 100.0, "%", CLAP_PARAM_IS_AUTOMATABLE},
    {"Bypass", "Output", 0.0, 1.0, 0.0, "", CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_BYPASS}
};

omega_plugin_t *omega_from_plugin(const clap_plugin_t *plugin) {
    return plugin ? (omega_plugin_t *)plugin->plugin_data : NULL;
}

const omega_param_spec_t *omega_get_param_spec(uint32_t index) {
    return index < OMEGA_PARAM_COUNT ? &param_specs[index] : NULL;
}

double omega_get_param_value(const omega_plugin_t *plugin, uint32_t index) {
    if (!plugin || index >= OMEGA_PARAM_COUNT) return 0.0;
    return atomic_load_explicit(&plugin->params[index], memory_order_relaxed);
}

double omega_get_meter_value(const omega_plugin_t *plugin) {
    if (!plugin || !plugin->dsp) return 0.0;
    double value = omega_fet76_get_meter(plugin->dsp, 0);
    if (!isfinite(value)) return 0.0;
    if (value < 0.0) return 0.0;
    if (value > 30.0) return 30.0;
    return value;
}

static double clamp_parameter(const omega_param_spec_t *spec, double value) {
    if (!spec) return 0.0;
    if (!isfinite(value)) return spec->default_value;
    if (value < spec->min_value) return spec->min_value;
    if (value > spec->max_value) return spec->max_value;
    if ((spec->flags & CLAP_PARAM_IS_STEPPED) != 0u) value = round(value);
    return value;
}

void omega_apply_parameter(omega_plugin_t *plugin, uint32_t index, double value) {
    const omega_param_spec_t *spec = omega_get_param_spec(index);
    if (!plugin || !spec) return;
    value = clamp_parameter(spec, value);
    atomic_store_explicit(&plugin->params[index], value, memory_order_relaxed);
    if (plugin->dsp) omega_fet76_set_parameter(plugin->dsp, (int)index, value);
}

static void request_param_flush(omega_plugin_t *plugin) {
    if (plugin && plugin->host_params && plugin->host_params->request_flush)
        plugin->host_params->request_flush(plugin->host);
}

void omega_gui_gesture_begin(omega_plugin_t *plugin, uint32_t index) {
    if (!plugin || index >= OMEGA_PARAM_COUNT) return;
    atomic_store_explicit(&plugin->pending_begin[index], 1, memory_order_release);
    request_param_flush(plugin);
}

void omega_gui_set_value(omega_plugin_t *plugin, uint32_t index, double value) {
    if (!plugin || index >= OMEGA_PARAM_COUNT) return;
    omega_apply_parameter(plugin, index, value);
    atomic_store_explicit(&plugin->pending_value[index], 1, memory_order_release);
    request_param_flush(plugin);
}

void omega_gui_gesture_end(omega_plugin_t *plugin, uint32_t index) {
    if (!plugin || index >= OMEGA_PARAM_COUNT) return;
    atomic_store_explicit(&plugin->pending_end[index], 1, memory_order_release);
    request_param_flush(plugin);
}

static bool param_id_to_index(const omega_plugin_t *plugin, clap_id id, uint32_t *index) {
    if (!plugin || !index || id == 0 || id > OMEGA_PARAM_COUNT) return false;
    *index = id - 1u;
    return true;
}

static void apply_event(omega_plugin_t *plugin, const clap_event_header_t *header) {
    if (!plugin || !header || header->space_id != CLAP_CORE_EVENT_SPACE_ID || header->type != CLAP_EVENT_PARAM_VALUE)
        return;
    if (header->size < sizeof(clap_event_param_value_t)) return;

    const clap_event_param_value_t *event = (const clap_event_param_value_t *)header;
    uint32_t index = 0;
    if (param_id_to_index(plugin, event->param_id, &index))
        omega_apply_parameter(plugin, index, event->value);
}

static bool plugin_init(const clap_plugin_t *plugin) {
    omega_plugin_t *p = omega_from_plugin(plugin);
    if (!p || !p->host) return false;
    if (p->host->get_extension)
        p->host_params = (const clap_host_params_t *)p->host->get_extension(p->host, CLAP_EXT_PARAMS);
    return omega_fet76_abi_version() == 1;
}

static void plugin_destroy(const clap_plugin_t *plugin) {
    omega_plugin_t *p = omega_from_plugin(plugin);
    if (!p) return;
    omega_gui_force_destroy(p);
    if (p->dsp) omega_fet76_destroy(p->dsp);
    free(p);
}

static bool plugin_activate(const clap_plugin_t *plugin, double sample_rate, uint32_t min_frames_count, uint32_t max_frames_count) {
    (void)min_frames_count;
    (void)max_frames_count;
    omega_plugin_t *p = omega_from_plugin(plugin);
    if (!p || !p->dsp || !omega_fet76_activate(p->dsp, sample_rate)) return false;
    for (uint32_t i = 0; i < OMEGA_PARAM_COUNT; ++i)
        omega_fet76_set_parameter(p->dsp, (int)i, omega_get_param_value(p, i));
    return true;
}

static void plugin_deactivate(const clap_plugin_t *plugin) { (void)plugin; }
static bool plugin_start_processing(const clap_plugin_t *plugin) { (void)plugin; return true; }
static void plugin_stop_processing(const clap_plugin_t *plugin) { (void)plugin; }

static void plugin_reset(const clap_plugin_t *plugin) {
    omega_plugin_t *p = omega_from_plugin(plugin);
    if (p && p->dsp) omega_fet76_reset(p->dsp);
}

static clap_process_status process_chunk(omega_plugin_t *p, const clap_process_t *process, uint32_t begin, uint32_t end) {
    if (end <= begin) return CLAP_PROCESS_CONTINUE;
    if (process->audio_inputs_count < 1 || process->audio_outputs_count < 1) return CLAP_PROCESS_ERROR;
    const clap_audio_buffer_t *in = &process->audio_inputs[0];
    clap_audio_buffer_t *out = &process->audio_outputs[0];
    if (!in->data32 || !out->data32 || in->channel_count < 2 || out->channel_count < 2) return CLAP_PROCESS_ERROR;
    if (!in->data32[0] || !in->data32[1] || !out->data32[0] || !out->data32[1]) return CLAP_PROCESS_ERROR;

    int frames = (int)(end - begin);
    return omega_fet76_process(p->dsp,
        in->data32[0] + begin,
        in->data32[1] + begin,
        out->data32[0] + begin,
        out->data32[1] + begin,
        frames) ? CLAP_PROCESS_CONTINUE : CLAP_PROCESS_ERROR;
}

static clap_process_status plugin_process(const clap_plugin_t *plugin, const clap_process_t *process) {
    omega_plugin_t *p = omega_from_plugin(plugin);
    if (!p || !p->dsp || !process) return CLAP_PROCESS_ERROR;

    uint32_t position = 0;
    uint32_t event_count = process->in_events && process->in_events->size ? process->in_events->size(process->in_events) : 0;
    for (uint32_t i = 0; i < event_count; ++i) {
        const clap_event_header_t *header = process->in_events->get(process->in_events, i);
        if (!header) continue;
        uint32_t event_time = header->time > process->frames_count ? process->frames_count : header->time;
        if (event_time > position) {
            clap_process_status status = process_chunk(p, process, position, event_time);
            if (status == CLAP_PROCESS_ERROR) return status;
            position = event_time;
        }
        apply_event(p, header);
    }
    return process_chunk(p, process, position, process->frames_count);
}

static uint32_t audio_ports_count(const clap_plugin_t *plugin, bool is_input) {
    (void)plugin;
    (void)is_input;
    return 1;
}

static bool audio_ports_get(const clap_plugin_t *plugin, uint32_t index, bool is_input, clap_audio_port_info_t *info) {
    (void)plugin;
    if (!info || index != 0) return false;
    memset(info, 0, sizeof(*info));
    info->id = 0;
    snprintf(info->name, sizeof(info->name), "%s", is_input ? "Stereo Input" : "Stereo Output");
    info->flags = CLAP_AUDIO_PORT_IS_MAIN;
    info->channel_count = 2;
    info->port_type = CLAP_PORT_STEREO;
    info->in_place_pair = 0;
    return true;
}

static const clap_plugin_audio_ports_t audio_ports_extension = {
    .count = audio_ports_count,
    .get = audio_ports_get,
};

static uint32_t params_count(const clap_plugin_t *plugin) {
    (void)plugin;
    return OMEGA_PARAM_COUNT;
}

static bool params_get_info(const clap_plugin_t *plugin, uint32_t param_index, clap_param_info_t *info) {
    (void)plugin;
    const omega_param_spec_t *spec = omega_get_param_spec(param_index);
    if (!info || !spec) return false;

    memset(info, 0, sizeof(*info));
    info->id = param_index + 1u;
    info->flags = spec->flags;
    info->cookie = NULL;
    snprintf(info->name, sizeof(info->name), "%s", spec->name);
    snprintf(info->module, sizeof(info->module), "%s", spec->module);
    info->min_value = spec->min_value;
    info->max_value = spec->max_value;
    info->default_value = spec->default_value;
    return true;
}

static bool params_get_value(const clap_plugin_t *plugin, clap_id param_id, double *out_value) {
    omega_plugin_t *p = omega_from_plugin(plugin);
    uint32_t index = 0;
    if (!out_value || !param_id_to_index(p, param_id, &index)) return false;
    *out_value = omega_get_param_value(p, index);
    return true;
}

static const char *ratio_label(int index) {
    switch (index) {
        case 0: return "4:1";
        case 1: return "8:1";
        case 2: return "12:1";
        case 3: return "20:1";
        default: return "ALL";
    }
}

static bool params_value_to_text(const clap_plugin_t *plugin, clap_id param_id, double value, char *out_buffer, uint32_t capacity) {
    omega_plugin_t *p = omega_from_plugin(plugin);
    uint32_t index = 0;
    if (!out_buffer || capacity == 0 || !param_id_to_index(p, param_id, &index)) return false;
    const omega_param_spec_t *spec = omega_get_param_spec(index);
    if (!spec) return false;

    value = clamp_parameter(spec, value);
    if (index == PARAM_RATIO) {
        snprintf(out_buffer, capacity, "%s", ratio_label((int)value));
    } else if (index == PARAM_BYPASS) {
        snprintf(out_buffer, capacity, "%s", value >= 0.5 ? "On" : "Off");
    } else if (index == PARAM_ATTACK) {
        snprintf(out_buffer, capacity, "%.3f ms", value);
    } else if (index == PARAM_RELEASE) {
        snprintf(out_buffer, capacity, "%.0f ms", value);
    } else if (spec->unit && spec->unit[0]) {
        snprintf(out_buffer, capacity, "%.2f %s", value, spec->unit);
    } else {
        snprintf(out_buffer, capacity, "%.3f", value);
    }
    return true;
}

static int text_equals_ignore_case(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static bool params_text_to_value(const clap_plugin_t *plugin, clap_id param_id, const char *text, double *out_value) {
    omega_plugin_t *p = omega_from_plugin(plugin);
    uint32_t index = 0;
    if (!text || !out_value || !param_id_to_index(p, param_id, &index)) return false;
    const omega_param_spec_t *spec = omega_get_param_spec(index);
    if (!spec) return false;

    if (index == PARAM_RATIO) {
        if (text_equals_ignore_case(text, "ALL")) { *out_value = 4.0; return true; }
        const char *labels[] = {"4:1", "8:1", "12:1", "20:1"};
        for (int i = 0; i < 4; ++i) {
            if (text_equals_ignore_case(text, labels[i])) { *out_value = (double)i; return true; }
        }
    }
    if (index == PARAM_BYPASS) {
        if (text_equals_ignore_case(text, "on")) { *out_value = 1.0; return true; }
        if (text_equals_ignore_case(text, "off")) { *out_value = 0.0; return true; }
    }

    char *end = NULL;
    double parsed = strtod(text, &end);
    if (end == text || !isfinite(parsed)) return false;
    *out_value = clamp_parameter(spec, parsed);
    return true;
}

static bool push_gesture(const clap_output_events_t *out, uint32_t index, uint16_t type) {
    if (!out || !out->try_push) return false;
    clap_event_param_gesture_t event;
    memset(&event, 0, sizeof(event));
    event.header.size = (uint32_t)sizeof(event);
    event.header.time = 0;
    event.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
    event.header.type = type;
    event.param_id = index + 1u;
    return out->try_push(out, &event.header);
}

static bool push_value(const omega_plugin_t *p, const clap_output_events_t *out, uint32_t index) {
    if (!p || !out || !out->try_push) return false;
    clap_event_param_value_t event;
    memset(&event, 0, sizeof(event));
    event.header.size = (uint32_t)sizeof(event);
    event.header.time = 0;
    event.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
    event.header.type = CLAP_EVENT_PARAM_VALUE;
    event.param_id = index + 1u;
    event.note_id = -1;
    event.port_index = -1;
    event.channel = -1;
    event.key = -1;
    event.value = omega_get_param_value(p, index);
    return out->try_push(out, &event.header);
}

static void publish_pending(omega_plugin_t *p, const clap_output_events_t *out) {
    if (!p || !out || !out->try_push) return;
    for (uint32_t i = 0; i < OMEGA_PARAM_COUNT; ++i) {
        if (atomic_exchange_explicit(&p->pending_begin[i], 0, memory_order_acq_rel) != 0) {
            if (!push_gesture(out, i, CLAP_EVENT_PARAM_GESTURE_BEGIN))
                atomic_store_explicit(&p->pending_begin[i], 1, memory_order_release);
        }
        if (atomic_exchange_explicit(&p->pending_value[i], 0, memory_order_acq_rel) != 0) {
            if (!push_value(p, out, i))
                atomic_store_explicit(&p->pending_value[i], 1, memory_order_release);
        }
        if (atomic_exchange_explicit(&p->pending_end[i], 0, memory_order_acq_rel) != 0) {
            if (!push_gesture(out, i, CLAP_EVENT_PARAM_GESTURE_END))
                atomic_store_explicit(&p->pending_end[i], 1, memory_order_release);
        }
    }
}

static void params_flush(const clap_plugin_t *plugin, const clap_input_events_t *in, const clap_output_events_t *out) {
    omega_plugin_t *p = omega_from_plugin(plugin);
    if (!p) return;
    if (in && in->size && in->get) {
        uint32_t count = in->size(in);
        for (uint32_t i = 0; i < count; ++i) apply_event(p, in->get(in, i));
    }
    publish_pending(p, out);
}

static const clap_plugin_params_t params_extension = {
    .count = params_count,
    .get_info = params_get_info,
    .get_value = params_get_value,
    .value_to_text = params_value_to_text,
    .text_to_value = params_text_to_value,
    .flush = params_flush,
};

static bool stream_write_all(const clap_ostream_t *stream, const void *data, uint64_t size) {
    if (!stream || !stream->write) return false;
    const uint8_t *ptr = (const uint8_t *)data;
    uint64_t done = 0;
    while (done < size) {
        int64_t written = stream->write(stream, ptr + done, size - done);
        if (written <= 0) return false;
        done += (uint64_t)written;
    }
    return true;
}

static bool stream_read_all(const clap_istream_t *stream, void *data, uint64_t size) {
    if (!stream || !stream->read) return false;
    uint8_t *ptr = (uint8_t *)data;
    uint64_t done = 0;
    while (done < size) {
        int64_t read_count = stream->read(stream, ptr + done, size - done);
        if (read_count <= 0) return false;
        done += (uint64_t)read_count;
    }
    return true;
}

static bool state_save(const clap_plugin_t *plugin, const clap_ostream_t *stream) {
    omega_plugin_t *p = omega_from_plugin(plugin);
    if (!p) return false;
    const uint32_t magic = 0x3637464Fu; /* OF76 */
    const uint32_t version = 1u;
    const uint32_t count = OMEGA_PARAM_COUNT;
    if (!stream_write_all(stream, &magic, sizeof(magic)) ||
        !stream_write_all(stream, &version, sizeof(version)) ||
        !stream_write_all(stream, &count, sizeof(count))) return false;
    for (uint32_t i = 0; i < OMEGA_PARAM_COUNT; ++i) {
        double value = omega_get_param_value(p, i);
        if (!stream_write_all(stream, &value, sizeof(value))) return false;
    }
    return true;
}

static bool state_load(const clap_plugin_t *plugin, const clap_istream_t *stream) {
    omega_plugin_t *p = omega_from_plugin(plugin);
    if (!p) return false;
    uint32_t magic = 0, version = 0, count = 0;
    if (!stream_read_all(stream, &magic, sizeof(magic)) ||
        !stream_read_all(stream, &version, sizeof(version)) ||
        !stream_read_all(stream, &count, sizeof(count))) return false;
    if (magic != 0x3637464Fu || version != 1u || count != OMEGA_PARAM_COUNT) return false;
    for (uint32_t i = 0; i < OMEGA_PARAM_COUNT; ++i) {
        double value = 0.0;
        if (!stream_read_all(stream, &value, sizeof(value))) return false;
        omega_apply_parameter(p, i, value);
    }
    if (p->host_params && p->host_params->rescan) p->host_params->rescan(p->host, CLAP_PARAM_RESCAN_VALUES);
    return true;
}

static const clap_plugin_state_t state_extension = {
    .save = state_save,
    .load = state_load,
};

static const void *plugin_get_extension(const clap_plugin_t *plugin, const char *id) {
    (void)plugin;
    if (!id) return NULL;
    if (strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0) return &audio_ports_extension;
    if (strcmp(id, CLAP_EXT_PARAMS) == 0) return &params_extension;
    if (strcmp(id, CLAP_EXT_STATE) == 0) return &state_extension;
    if (strcmp(id, CLAP_EXT_GUI) == 0) return &omega_gui_extension;
    return NULL;
}

static void plugin_on_main_thread(const clap_plugin_t *plugin) { (void)plugin; }

static const clap_plugin_t *create_plugin(const clap_host_t *host) {
    if (!host) return NULL;
    omega_plugin_t *p = (omega_plugin_t *)calloc(1, sizeof(*p));
    if (!p) return NULL;
    p->host = host;
    p->dsp = omega_fet76_create();
    if (!p->dsp) { free(p); return NULL; }

    for (uint32_t i = 0; i < OMEGA_PARAM_COUNT; ++i) {
        atomic_init(&p->params[i], param_specs[i].default_value);
        atomic_init(&p->pending_begin[i], 0);
        atomic_init(&p->pending_value[i], 0);
        atomic_init(&p->pending_end[i], 0);
        omega_fet76_set_parameter(p->dsp, (int)i, param_specs[i].default_value);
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

static uint32_t factory_get_plugin_count(const clap_plugin_factory_t *factory) { (void)factory; return 1; }

static const clap_plugin_descriptor_t *factory_get_plugin_descriptor(const clap_plugin_factory_t *factory, uint32_t index) {
    (void)factory;
    return index == 0 ? &descriptor : NULL;
}

static const clap_plugin_t *factory_create_plugin(const clap_plugin_factory_t *factory, const clap_host_t *host, const char *plugin_id) {
    (void)factory;
    if (!host || !plugin_id || !clap_version_is_compatible(host->clap_version)) return NULL;
    return strcmp(plugin_id, descriptor.id) == 0 ? create_plugin(host) : NULL;
}

static const clap_plugin_factory_t plugin_factory = {
    .get_plugin_count = factory_get_plugin_count,
    .get_plugin_descriptor = factory_get_plugin_descriptor,
    .create_plugin = factory_create_plugin,
};

static pthread_mutex_t entry_mutex = PTHREAD_MUTEX_INITIALIZER;
static int entry_init_count = 0;

static bool entry_init(const char *plugin_path) {
    (void)plugin_path;
    pthread_mutex_lock(&entry_mutex);
    ++entry_init_count;
    pthread_mutex_unlock(&entry_mutex);
    return omega_fet76_abi_version() == 1;
}

static void entry_deinit(void) {
    pthread_mutex_lock(&entry_mutex);
    if (entry_init_count > 0) --entry_init_count;
    pthread_mutex_unlock(&entry_mutex);
}

static const void *entry_get_factory(const char *factory_id) {
    if (!factory_id || strcmp(factory_id, CLAP_PLUGIN_FACTORY_ID) != 0) return NULL;
    return &plugin_factory;
}

CLAP_EXPORT const clap_plugin_entry_t clap_entry = {
    .clap_version = CLAP_VERSION_INIT,
    .init = entry_init,
    .deinit = entry_deinit,
    .get_factory = entry_get_factory,
};
