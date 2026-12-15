// Compile with the same ArduinoJson headers as the Waveshare build.
#include <ArduinoJson.h>
#include "Modules/HMIModule/ConfigIoRows.h"
#include <cassert>
#include <map>
#include <string>
#include <vector>

struct JsonModule {
    JsonObjectConst obj;
    bool isNull() const { return obj.isNull(); }
    int integer(const char* key, int fallback) const { return obj[key] | fallback; }
    template<class Emit> void field(const char* key, Emit emit) const {
        if (obj.containsKey(key)) emit(obj[key]);
    }
    template<class Emit> void each(Emit emit) const {
        for (JsonPairConst kv : obj) emit(kv.key().c_str(), kv.value());
    }
};
int main() {
    std::map<std::string,std::string> modules{
        {"io/input/a01",R"({"a01_c0":5,"a01_c1":3,"a01_unit":"V","a01_name":"A","a01_prec":2,"binding_port":0,"secondary_binding_port":4,"secondary_c0":8,"secondary_c1":9})"},
        {"io/output/d02",R"({"d02_name":"chlorine","binding_port":4})"},
        {"io/output/d07",R"({"d07_name":"backup"})"},
        {"pdm/pd2",R"({"enabled":true,"flow_l_h":42,"driver":"{}"})"},
        {"poollogic/devices",R"({"dis_pump_slot":2,"robot_slot":2})"},
        {"poollogic/chlorine",R"({"dis_setpoint":700})"},
        {"poollogic/robot",R"({"robot_day_1":true})"}
    };
    DynamicJsonDocument doc(2048);
    auto rows = [&](const char* path) {
        std::vector<std::string> result;
        ConfigIoRows::visit(path, [&](const char* module) {
            doc.clear();
            auto it = modules.find(module);
            if (it != modules.end()) assert(!deserializeJson(doc,it->second));
            return JsonModule{doc.as<JsonObjectConst>()};
        }, [&](const char* module, const char* key, JsonVariantConst value, bool editable) {
            assert(!value.isNull());
            result.emplace_back(std::string(module)+"/"+key+(editable?"":"!"));
        });
        return result;
    };
    auto a = rows("io/input/a01");
    assert(a.size()==9 && a[1]=="io/input/a01/a01_prec" && a[4]=="io/input/a01/a01_c0!" && a[8]=="io/input/a01/secondary_c1");
    for (int mode=0;mode<3;++mode) {
        modules["io/input/i00"] = std::string(R"({"i00_name":"I","mode":)") + std::to_string(mode) +
            R"(,"flow_unit":1,"edge_mode":0,"counter_reset":2,"counter_debounce_us":10,"i00_c0":3,"i00_prec":0})";
        auto i=rows("io/input/i00");
        assert(i.size()==(mode?7:2));
        if (mode==1) assert(i[3]=="io/input/i00/counter_reset");
        if (mode==2) assert(i[2]=="io/input/i00/flow_unit");
    }
    auto d=rows("io/output/d02");
    assert(d.size()==7 && d[3]=="pdm/pd2/driver!" && d[4]=="poollogic/chlorine/dis_setpoint");
    assert(d[5]=="poollogic/robot/robot_day_1" && d.back()=="pdm/pd2/flow_l_h");
    modules["poollogic/devices"]=R"({"dis_pump_slot":7,"robot_slot":255})";
    assert(rows("io/output/d02").size()==5);
    assert(rows("io/output/d07").back()=="poollogic/chlorine/dis_setpoint");
}
