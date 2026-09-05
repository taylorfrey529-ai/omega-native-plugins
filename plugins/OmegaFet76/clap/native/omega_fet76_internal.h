#pragma once

#include "clap_minimal.h"

#include <stdatomic.h>
#include <stdint.h>

typedef struct omega_gui omega_gui_t;

typedef struct omega_param_spec {
    const char *name;
    const char *module;
    double min_value;
    double max_value;
    double default_value;
    const char *unit;
    uint32_t flags;
} omega_param_spec_t;

typedef struct omega_plugin {
    clap_plugin_t plugin;
    const clap_host_t *host;
    const clap_host_params_t *host_params;
    void *dsp;
    _Atomic double params[7];
    _Atomic int pending_begin[7];
    _Atomic int pending_value[7];
    _Atomic int pending_end[7];
    omega_gui_t *gui;
} omega_plugin_t;

omega_plugin_t *omega_from_plugin(const clap_plugin_t *plugin);
const omega_param_spec_t *omega_get_param_spec(uint32_t index);
double omega_get_param_value(const omega_plugin_t *plugin, uint32_t index);
double omega_get_meter_value(const omega_plugin_t *plugin);
void omega_apply_parameter(omega_plugin_t *plugin, uint32_t index, double value);
void omega_gui_gesture_begin(omega_plugin_t *plugin, uint32_t index);
void omega_gui_set_value(omega_plugin_t *plugin, uint32_t index, double value);
void omega_gui_gesture_end(omega_plugin_t *plugin, uint32_t index);

extern const clap_plugin_gui_t omega_gui_extension;
void omega_gui_force_destroy(omega_plugin_t *plugin);
