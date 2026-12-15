#pragma once
#include <initializer_list>
#include <cstring>
#include <cstdio>
#include "Core/Services/IConfig.h"

// Keep the physical store path with every row. The menu is a projection,
// never a second configuration tree. load() invalidates the previous object.
namespace ConfigIoRows {
struct TypedModule {
    const ConfigStoreService* service;
    const char* path;
    bool isNull() const {
        return !service || !service->visitValues || !service->visitValues(service->ctx, path, nullptr,
            [](void*, const char*, const ConfigReadValue&) {}, nullptr);
    }
    template<class Emit> void field(const char* key, Emit emit) const {
        service->visitValues(service->ctx, path, key,
            [](void* ctx, const char*, const ConfigReadValue& v) {
                (*static_cast<Emit*>(ctx))(v);
            }, &emit);
    }
    int integer(const char* key, int fallback) const {
        field(key, [&](const ConfigReadValue& v) {
            if (v.type == ConfigReadValue::Type::Integer) fallback = v.integer;
        });
        return fallback;
    }
    template<class Emit> void each(Emit emit) const {
        service->visitValues(service->ctx, path, nullptr,
            [](void* ctx, const char* key, const ConfigReadValue& v) {
                (*static_cast<Emit*>(ctx))(key, v);
            }, &emit);
    }
};

struct Assignment { const char* key; const char* module; };
static constexpr Assignment assignments[] = {
    {"dis_pump_slot","poollogic/chlorine"}, {"fill_slot","poollogic/refill"},
    {"filtr_slot","poollogic/filtration"}, {"heater_slot","poollogic/heater"},
    {"ph_pump_slot","poollogic/ph"}, {"robot_slot","poollogic/robot"},
    {"swg_slot","poollogic/swg"}
};

template<class Load, class Emit>
void visit(const char* store, Load load, Emit emit)
{
    auto obj = load(store);
    if (obj.isNull()) return;
    const char* id = strrchr(store, '/');
    id = id ? id + 1 : store;
    const bool numbered = strlen(id) == 3 && id[1] >= '0' && id[1] <= '9' && id[2] >= '0' && id[2] <= '9';
    const bool input = numbered && strncmp(store, "io/input/", 9) == 0;
    const bool output = numbered && strncmp(store, "io/output/d", 11) == 0;
    auto fields = [&](const char* path, std::initializer_list<const char*> names, bool editable = true) {
        for (const char* name : names) {
            char key[32]{};
            if (*name == '_') {
                snprintf(key, sizeof(key), "%s%s", id, name);
                name = key;
            }
            obj.field(name, [&](const auto& value) { emit(path, name, value, editable); });
        }
    };
    if (input && *id == 'a') {
        fields(store, {"_name","_prec","_unit","binding_port"});
        auto connected = [&](const char* key) {
            const unsigned port = obj.integer(key, 0);
            return port > 0 && port < 65535;
        };
        fields(store, {"_c0","_c1"}, connected("binding_port"));
        fields(store, {"secondary_binding_port"});
        fields(store, {"secondary_c0","secondary_c1"}, connected("secondary_binding_port"));
        return;
    }
    if (input && *id == 'i') {
        fields(store, {"_name","binding_port","secondary_binding_port","_active_high","_pull_mode","mode"});
        const int mode = obj.integer("mode", 0);
        if (mode == 2) fields(store, {"flow_unit"});
        if (mode == 1 || mode == 2) {
            fields(store, {"counter_debounce_us"});
            if (mode == 1) fields(store, {"counter_reset"});
            fields(store, {"edge_mode","_c0","_prec"});
        }
        return;
    }
    auto all = [&](const char* path) {
        obj.each([&](const char* key, const auto& value) { emit(path, key, value, true); });
    };
    if (!output) { all(store); return; }

    const int slot = (id[1]-'0')*10 + id[2]-'0';
    char pdm[16]{};
    snprintf(pdm, sizeof(pdm), "pdm/pd%d", slot);
    fields(store, {"_name"});
    obj = load(pdm);
    fields(pdm, {"enabled","depends_on_mask","max_uptime_day_s"});
    obj = load(store);
    fields(store, {"retain_on_warm_reboot","_initial_on","binding_port","secondary_binding_port",
                   "_active_high","_momentary","_pulse_ms"});
    // A structured driver cannot be edited safely in the short text widget.
    obj = load(pdm);
    fields(pdm, {"driver"}, false);
    obj = load("poollogic/devices");
    unsigned matches = 0;
    for (unsigned i = 0; i < sizeof(assignments)/sizeof(assignments[0]); ++i)
        if (obj.integer(assignments[i].key, -1) == slot) matches |= 1U << i;
    for (unsigned i = 0; matches; ++i, matches >>= 1) {
        if (!(matches & 1U)) continue;
        obj = load(assignments[i].module);
        all(assignments[i].module);
    }
    obj = load(pdm);
    fields(pdm, {"flow_l_h","requested_rpm","tank_cap_ml","tank_init_ml"});
}
}
