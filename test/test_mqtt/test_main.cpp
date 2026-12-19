#include <unity.h>
#include <ArduinoJson.h>
#include "core/MqttPayloads.h"

using namespace bms;

void setUp() {}
void tearDown() {}

static BatteryReading sample() {
  BatteryReading r;
  r.voltage_v = 13.35f;
  r.current_a = -2.5f;
  r.power_w = -33.375f;
  r.soc_pct = 99;
  r.soh_pct = 100;
  r.remaining_ah = 19.89f;
  r.full_ah = 20.0f;
  r.cycles = 3;
  r.temps_c = {21, 26, 26, 26, 22, 26};
  r.cell_count = 4;
  r.cells_mv[0] = 3332;
  r.cells_mv[1] = 3345;
  r.cells_mv[2] = 3343;
  r.cells_mv[3] = 3331;
  return r;
}

void test_topics() {
  TEST_ASSERT_EQUAL_STRING("c0ffee011a2b", mqtt::macId("C0:FF:EE:01:1A:2B").c_str());
  TEST_ASSERT_EQUAL_STRING("bms-monitor/a1b2c3/status", mqtt::statusTopic("a1b2c3").c_str());
  TEST_ASSERT_EQUAL_STRING("bms-monitor/a1b2c3/c0ffee011a2b/state",
                           mqtt::stateTopic("a1b2c3", "c0:ff:ee:01:1a:2b").c_str());
}

void test_state_json() {
  const std::string json = mqtt::stateJson(sample(), "2026-12-17T17:05:00-08:00");
  JsonDocument d;
  TEST_ASSERT_TRUE(deserializeJson(d, json) == DeserializationError::Ok);
  TEST_ASSERT_EQUAL_STRING("2026-12-17T17:05:00-08:00", d["time"].as<const char*>());
  TEST_ASSERT_FLOAT_WITHIN(0.0005, 13.35, d["voltage_v"].as<double>());
  TEST_ASSERT_FLOAT_WITHIN(0.0005, -2.5, d["current_a"].as<double>());
  TEST_ASSERT_FLOAT_WITHIN(0.006, -33.38, d["power_w"].as<double>());
  TEST_ASSERT_EQUAL(99, d["soc_pct"].as<int>());
  TEST_ASSERT_EQUAL(22, d["t_ambient_c"].as<int>());
  TEST_ASSERT_EQUAL(14, d["cell_spread_mv"].as<int>());
  TEST_ASSERT_EQUAL(4, d["cells"].size());
  TEST_ASSERT_FLOAT_WITHIN(0.0005, 3.345, d["cells"][1].as<double>());
}

void test_discovery_messages() {
  auto msgs = mqtt::discovery("a1b2c3", "ECO1A2B", "c0:ff:ee:01:1a:2b", 4, 900);
  TEST_ASSERT_EQUAL(21, msgs.size());
  TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/bms_c0ffee011a2b/voltage/config", msgs[0].topic.c_str());
  JsonDocument d;
  TEST_ASSERT_TRUE(deserializeJson(d, msgs[0].payload) == DeserializationError::Ok);
  TEST_ASSERT_EQUAL_STRING("Voltage", d["name"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("bms_c0ffee011a2b_voltage", d["unique_id"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("bms-monitor/a1b2c3/c0ffee011a2b/state", d["state_topic"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("{{ value_json.voltage_v }}", d["value_template"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("V", d["unit_of_measurement"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("voltage", d["device_class"].as<const char*>());
  TEST_ASSERT_EQUAL(900, d["expire_after"].as<int>());
  TEST_ASSERT_EQUAL_STRING("bms_c0ffee011a2b", d["device"]["identifiers"][0].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("ECO1A2B", d["device"]["name"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("ECO-WORTHY", d["device"]["manufacturer"].as<const char*>());
  const auto& last = msgs.back();
  TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/bms_c0ffee011a2b/cell4/config", last.topic.c_str());
  JsonDocument c;
  deserializeJson(c, last.payload);
  TEST_ASSERT_EQUAL_STRING("{{ value_json.cells[3] | default(none) }}", c["value_template"].as<const char*>());
}

void test_discovery_without_cells() {
  auto msgs = mqtt::discovery("id", "B", "aa:bb:cc:dd:ee:ff", 0, 0);
  TEST_ASSERT_EQUAL(14, msgs.size());
  JsonDocument d;
  deserializeJson(d, msgs[0].payload);
  TEST_ASSERT_TRUE(d["expire_after"].isNull());
}

static bool endsWith(const std::string& s, const std::string& suffix) {
  return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

void test_cell_templates_tolerate_missing_values() {
  auto msgs = mqtt::discovery("id", "B", "aa:bb:cc:dd:ee:ff", 2, 0);
  int checked = 0;
  for (const auto& m : msgs) {
    const bool cellDependent = endsWith(m.topic, "/cell_min/config") || endsWith(m.topic, "/cell_max/config") ||
                               endsWith(m.topic, "/cell_spread/config") || endsWith(m.topic, "/cell1/config") ||
                               endsWith(m.topic, "/cell2/config");
    const bool voltage = endsWith(m.topic, "/voltage/config");
    if (!cellDependent && !voltage) continue;
    JsonDocument d;
    TEST_ASSERT_TRUE(deserializeJson(d, m.payload) == DeserializationError::Ok);
    TEST_ASSERT_NOT_NULL(d["value_template"].as<const char*>());
    const std::string tpl = d["value_template"].as<const char*>();
    if (cellDependent) {
      TEST_ASSERT_TRUE(tpl.find("| default(none)") != std::string::npos);
    } else {
      TEST_ASSERT_EQUAL_STRING("{{ value_json.voltage_v }}", tpl.c_str());
    }
    checked++;
  }
  TEST_ASSERT_EQUAL(6, checked);
}

void test_cell_count_is_clamped() {
  TEST_ASSERT_EQUAL(14 + 3 + 24, mqtt::discovery("id", "B", "aa:bb:cc:dd:ee:ff", 200, 0).size());
}

void test_payloads_fit_mqtt_buffer() {
  BatteryReading r24 = sample();
  r24.cell_count = 24;
  for (int i = 0; i < 24; i++) r24.cells_mv[i] = 3300;
  auto msgs = mqtt::discovery("a1b2c3", "ECO1A2B", "c0:ff:ee:01:1a:2b", 24, 900);
  TEST_ASSERT_EQUAL(14 + 3 + 24, msgs.size());
  for (const auto& m : msgs) {
    JsonDocument d;
    TEST_ASSERT_TRUE(deserializeJson(d, m.payload) == DeserializationError::Ok);
    TEST_ASSERT_TRUE(mqtt::kMqttFrameOverhead + m.topic.size() + m.payload.size() <= mqtt::kMqttBufferSize);
  }
  const std::string st = mqtt::stateTopic("a1b2c3", "c0:ff:ee:01:1a:2b");
  const std::string sj = mqtt::stateJson(r24, "2026-12-17T17:05:00-08:00");
  TEST_ASSERT_TRUE(mqtt::kMqttFrameOverhead + st.size() + sj.size() <= mqtt::kMqttBufferSize);
}

void test_state_json_without_cells() {
  BatteryReading r = sample();
  r.cell_count = 0;
  const std::string json = mqtt::stateJson(r, "2026-12-17T17:05:00-08:00");
  JsonDocument d;
  TEST_ASSERT_TRUE(deserializeJson(d, json) == DeserializationError::Ok);
  TEST_ASSERT_TRUE(d["cell_min_v"].isNull());
  TEST_ASSERT_EQUAL(0, d["cells"].size());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_topics);
  RUN_TEST(test_state_json);
  RUN_TEST(test_discovery_messages);
  RUN_TEST(test_discovery_without_cells);
  RUN_TEST(test_cell_templates_tolerate_missing_values);
  RUN_TEST(test_cell_count_is_clamped);
  RUN_TEST(test_payloads_fit_mqtt_buffer);
  RUN_TEST(test_state_json_without_cells);
  return UNITY_END();
}
