#include "MqttPayloads.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <cctype>
#include <cmath>

namespace bms::mqtt {
namespace {

double round3(double v) { return std::round(v * 1000.0) / 1000.0; }
double round2(double v) { return std::round(v * 100.0) / 100.0; }

struct SensorDef {
  std::string key;
  std::string name;
  std::string unit;
  std::string deviceClass;
  std::string stateClass;
  std::string tpl;
};

const char* kTempKeys[kTempCount] = {"t1_c", "t2_c", "t3_c", "t4_c", "t_ambient_c", "t_mos_c"};

}  // namespace

std::string macId(const std::string& mac) {
  std::string out;
  for (char c : mac)
    if (c != ':') out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

std::string statusTopic(const std::string& id) { return "bms-monitor/" + id + "/status"; }

std::string stateTopic(const std::string& id, const std::string& mac) {
  return "bms-monitor/" + id + "/" + macId(mac) + "/state";
}

std::string stateJson(const BatteryReading& r, const std::string& time) {
  JsonDocument d;
  d["time"] = time;
  d["voltage_v"] = round3(r.voltage_v);
  d["current_a"] = round3(r.current_a);
  d["power_w"] = round2(r.power_w);
  d["soc_pct"] = r.soc_pct;
  d["soh_pct"] = r.soh_pct;
  d["remaining_ah"] = round2(r.remaining_ah);
  d["full_ah"] = round2(r.full_ah);
  d["cycles"] = r.cycles;
  for (int i = 0; i < kTempCount; i++) d[kTempKeys[i]] = r.temps_c[i];
  d["cell_count"] = r.cell_count;
  if (r.cell_count) {
    d["cell_min_v"] = round3(r.cellMinMv() / 1000.0);
    d["cell_max_v"] = round3(r.cellMaxMv() / 1000.0);
    d["cell_spread_mv"] = r.cellSpreadMv();
  }
  JsonArray cells = d["cells"].to<JsonArray>();
  for (int i = 0; i < r.cell_count; i++) cells.add(round3(r.cells_mv[i] / 1000.0));
  std::string out;
  serializeJson(d, out);
  return out;
}

std::vector<Message> discovery(const std::string& id, const std::string& name, const std::string& mac,
                               uint8_t cellCount, int expireAfterS) {
  const std::string m = macId(mac);
  std::vector<SensorDef> defs = {
      {"voltage", "Voltage", "V", "voltage", "measurement", "{{ value_json.voltage_v }}"},
      {"current", "Current", "A", "current", "measurement", "{{ value_json.current_a }}"},
      {"power", "Power", "W", "power", "measurement", "{{ value_json.power_w }}"},
      {"soc", "State of charge", "%", "battery", "measurement", "{{ value_json.soc_pct }}"},
      {"soh", "State of health", "%", "", "measurement", "{{ value_json.soh_pct }}"},
      {"remaining", "Remaining capacity", "Ah", "", "measurement", "{{ value_json.remaining_ah }}"},
      {"full", "Full capacity", "Ah", "", "measurement", "{{ value_json.full_ah }}"},
      {"cycles", "Cycles", "", "", "total_increasing", "{{ value_json.cycles }}"},
      {"t1", "Temperature 1", "°C", "temperature", "measurement", "{{ value_json.t1_c }}"},
      {"t2", "Temperature 2", "°C", "temperature", "measurement", "{{ value_json.t2_c }}"},
      {"t3", "Temperature 3", "°C", "temperature", "measurement", "{{ value_json.t3_c }}"},
      {"t4", "Temperature 4", "°C", "temperature", "measurement", "{{ value_json.t4_c }}"},
      {"t_ambient", "Ambient temperature", "°C", "temperature", "measurement", "{{ value_json.t_ambient_c }}"},
      {"t_mos", "MOSFET temperature", "°C", "temperature", "measurement", "{{ value_json.t_mos_c }}"},
  };
  // Cell sensors use default(none) so HA shows unknown instead of logging a template error
  // when a later state message omits the value (cell_count 0) or has fewer cells.
  const int cells = std::min<int>(cellCount, kMaxCells);
  if (cells > 0) {
    defs.push_back({"cell_min", "Cell min", "V", "voltage", "measurement",
                    "{{ value_json.cell_min_v | default(none) }}"});
    defs.push_back({"cell_max", "Cell max", "V", "voltage", "measurement",
                    "{{ value_json.cell_max_v | default(none) }}"});
    defs.push_back({"cell_spread", "Cell spread", "mV", "voltage", "measurement",
                    "{{ value_json.cell_spread_mv | default(none) }}"});
    for (int i = 0; i < cells; i++) {
      const std::string n = std::to_string(i + 1);
      defs.push_back({"cell" + n, "Cell " + n, "V", "voltage", "measurement",
                      "{{ value_json.cells[" + std::to_string(i) + "] | default(none) }}"});
    }
  }

  std::vector<Message> out;
  for (const auto& def : defs) {
    JsonDocument d;
    d["name"] = def.name;
    d["unique_id"] = "bms_" + m + "_" + def.key;
    d["state_topic"] = stateTopic(id, mac);
    d["value_template"] = def.tpl;
    if (!def.unit.empty()) d["unit_of_measurement"] = def.unit;
    if (!def.deviceClass.empty()) d["device_class"] = def.deviceClass;
    if (!def.stateClass.empty()) d["state_class"] = def.stateClass;
    if (expireAfterS > 0) d["expire_after"] = expireAfterS;
    JsonObject dev = d["device"].to<JsonObject>();
    dev["identifiers"].to<JsonArray>().add("bms_" + m);
    dev["name"] = name;
    dev["manufacturer"] = "ECO-WORTHY";
    dev["model"] = "BMS";
    std::string payload;
    serializeJson(d, payload);
    out.push_back({"homeassistant/sensor/bms_" + m + "/" + def.key + "/config", payload});
  }
  return out;
}

}  // namespace bms::mqtt
