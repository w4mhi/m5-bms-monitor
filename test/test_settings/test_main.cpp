#include <unity.h>
#include "core/Settings.h"

using namespace bms;

void setUp() {}
void tearDown() {}

static const char* kExample = R"(
[general]
interval_min = 10
timezone = EET-2EEST,M3.5.0/3,M10.5.0/4
mute = true

[display]
brightness = 80
dim_after_s = 60

[alerts]
soc_low_pct = 15
cell_low_v = 2.90
cell_high_v = 3.60
cell_spread_mv = 80
temp_high_c = 45
missed_polls = 3

[battery1]
name = House
mac = C0:FF:EE:01:1A:2B
addr_type = 1

[battery2]
mac = c0:ff:ee:00:3c:4d

[wifi]
ssid1 = Home
pass1 = secret
ssid2 = Van
pass2 =

[mqtt]
enabled = yes
host = 192.168.1.10
port = 1884
user = ha
pass = pw
on_battery = 1
)";

void test_defaults_when_empty() {
  Settings s = Settings::fromIni(Ini());
  TEST_ASSERT_EQUAL(5, s.interval_min);
  TEST_ASSERT_EQUAL_STRING("PST8PDT,M3.2.0,M11.1.0", s.timezone.c_str());
  TEST_ASSERT_FALSE(s.mute);
  TEST_ASSERT_TRUE(s.touch_feedback);
  TEST_ASSERT_EQUAL(60, s.display.brightness_pct);
  TEST_ASSERT_EQUAL(120, s.display.dim_after_s);
  TEST_ASSERT_EQUAL(20, s.alerts.soc_low_pct);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.00f, s.alerts.cell_low_v);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.65f, s.alerts.cell_high_v);
  TEST_ASSERT_EQUAL(100, s.alerts.cell_spread_mv);
  TEST_ASSERT_EQUAL(50, s.alerts.temp_high_c);
  TEST_ASSERT_EQUAL(2, s.alerts.missed_polls);
  TEST_ASSERT_EQUAL(0, s.batteries.size());
  TEST_ASSERT_EQUAL(0, s.wifi.size());
  TEST_ASSERT_FALSE(s.mqtt.enabled);
  TEST_ASSERT_EQUAL(1883, s.mqtt.port);
  TEST_ASSERT_FALSE(s.mqtt.on_battery);
}

void test_retired_off_after_s_is_dropped_on_save() {
  Ini ini = Ini::parse("[display]\nbrightness = 80\noff_after_s = 600\n[custom]\nnote = hello\n");
  Settings s = Settings::fromIni(ini);
  TEST_ASSERT_EQUAL(80, s.display.brightness_pct);  // the old line loads without trouble
  s.toIni(ini);
  const std::string out = ini.serialize();
  TEST_ASSERT_EQUAL(std::string::npos, out.find("off_after_s"));
  TEST_ASSERT_TRUE(Ini::parse(out).has("custom", "note"));  // other unknown keys are kept
}

void test_reads_every_field() {
  Settings s = Settings::fromIni(Ini::parse(kExample));
  TEST_ASSERT_EQUAL(10, s.interval_min);
  TEST_ASSERT_EQUAL_STRING("EET-2EEST,M3.5.0/3,M10.5.0/4", s.timezone.c_str());
  TEST_ASSERT_TRUE(s.mute);
  TEST_ASSERT_EQUAL(80, s.display.brightness_pct);
  TEST_ASSERT_EQUAL(60, s.display.dim_after_s);
  TEST_ASSERT_EQUAL(15, s.alerts.soc_low_pct);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 2.90f, s.alerts.cell_low_v);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.60f, s.alerts.cell_high_v);
  TEST_ASSERT_EQUAL(80, s.alerts.cell_spread_mv);
  TEST_ASSERT_EQUAL(45, s.alerts.temp_high_c);
  TEST_ASSERT_EQUAL(3, s.alerts.missed_polls);
  TEST_ASSERT_EQUAL(2, s.batteries.size());
  TEST_ASSERT_EQUAL_STRING("House", s.batteries[0].name.c_str());
  TEST_ASSERT_EQUAL_STRING("c0:ff:ee:01:1a:2b", s.batteries[0].mac.c_str());
  TEST_ASSERT_EQUAL_UINT8(1, s.batteries[0].addr_type);
  TEST_ASSERT_EQUAL_STRING("c0:ff:ee:00:3c:4d", s.batteries[1].name.c_str());  // name defaults to the MAC
  TEST_ASSERT_EQUAL(2, s.wifi.size());
  TEST_ASSERT_EQUAL_STRING("Van", s.wifi[1].ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("", s.wifi[1].pass.c_str());
  TEST_ASSERT_TRUE(s.mqtt.enabled);
  TEST_ASSERT_EQUAL_STRING("192.168.1.10", s.mqtt.host.c_str());
  TEST_ASSERT_EQUAL(1884, s.mqtt.port);
  TEST_ASSERT_EQUAL_STRING("ha", s.mqtt.user.c_str());
  TEST_ASSERT_EQUAL_STRING("pw", s.mqtt.pass.c_str());
  TEST_ASSERT_TRUE(s.mqtt.on_battery);
}

void test_clamps_and_falls_back() {
  Settings s = Settings::fromIni(Ini::parse("[general]\ninterval_min = 0\n[display]\nbrightness = abc\n[mqtt]\nport = 70000\n"));
  TEST_ASSERT_EQUAL(1, s.interval_min);
  TEST_ASSERT_EQUAL(60, s.display.brightness_pct);
  TEST_ASSERT_EQUAL(65535, s.mqtt.port);
  s = Settings::fromIni(Ini::parse("[general]\ninterval_min = 500\n"));
  TEST_ASSERT_EQUAL(60, s.interval_min);
}

void test_on_battery_defaults_and_values() {
  Settings s = Settings::fromIni(Ini());
  TEST_ASSERT_EQUAL(60, s.on_battery.dim_after_s);
  TEST_ASSERT_EQUAL(180, s.on_battery.sleep_after_s);
  TEST_ASSERT_EQUAL(10, s.on_battery.read_min);
  TEST_ASSERT_EQUAL(75, s.on_battery.tap_mg);
  TEST_ASSERT_TRUE(s.on_battery.wake_dim);
  TEST_ASSERT_EQUAL(300, s.readPeriodS(true));
  TEST_ASSERT_EQUAL(600, s.readPeriodS(false));
  s = Settings::fromIni(Ini::parse("[on_battery]\ndim_after_s = 0\nsleep_after_s = 5\nread_min = 90\ntap_mg = 80\nwake_screen = Off\n"));
  TEST_ASSERT_EQUAL(0, s.on_battery.dim_after_s);
  TEST_ASSERT_EQUAL(30, s.on_battery.sleep_after_s);
  TEST_ASSERT_EQUAL(60, s.on_battery.read_min);
  TEST_ASSERT_FALSE(s.on_battery.wake_dim);
  Ini ini;
  s.toIni(ini);
  const Settings again = Settings::fromIni(Ini::parse(ini.serialize()));
  TEST_ASSERT_EQUAL(0, again.on_battery.dim_after_s);
  TEST_ASSERT_EQUAL(30, again.on_battery.sleep_after_s);
  TEST_ASSERT_EQUAL(60, again.on_battery.read_min);
  TEST_ASSERT_EQUAL(80, again.on_battery.tap_mg);
  TEST_ASSERT_FALSE(again.on_battery.wake_dim);
}

void test_power_steppers() {
  Settings s;
  s.stepPower(PowerItem::DimBattery, 1);
  TEST_ASSERT_EQUAL(120, s.on_battery.dim_after_s);
  s.on_battery.dim_after_s = 600;
  s.stepPower(PowerItem::DimBattery, 1);
  TEST_ASSERT_EQUAL(0, s.on_battery.dim_after_s);  // never
  s.stepPower(PowerItem::DimBattery, 1);
  TEST_ASSERT_EQUAL(0, s.on_battery.dim_after_s);
  s.stepPower(PowerItem::DimBattery, -1);
  TEST_ASSERT_EQUAL(600, s.on_battery.dim_after_s);
  s.stepPower(PowerItem::SleepBattery, -1);
  TEST_ASSERT_EQUAL(120, s.on_battery.sleep_after_s);
  s.on_battery.sleep_after_s = 30;
  s.stepPower(PowerItem::SleepBattery, -1);
  TEST_ASSERT_EQUAL(30, s.on_battery.sleep_after_s);
  s.stepPower(PowerItem::ReadBattery, 1);
  TEST_ASSERT_EQUAL(15, s.on_battery.read_min);
  s.stepPower(PowerItem::TapStrength, 1);
  TEST_ASSERT_EQUAL(100, s.on_battery.tap_mg);
  s.stepPower(PowerItem::TapStrength, -1);
  TEST_ASSERT_EQUAL(75, s.on_battery.tap_mg);
  s.display.dim_after_s = 100;  // from config.ini, between two steps
  s.stepPower(PowerItem::DimUsb, 1);
  TEST_ASSERT_EQUAL(120, s.display.dim_after_s);
}

void test_expiry_covers_the_battery_period() {
  Settings s;
  TEST_ASSERT_EQUAL(900, s.expireS());
  s.mqtt.on_battery = true;
  TEST_ASSERT_EQUAL(1800, s.expireS());
}

void test_duration_label() {
  TEST_ASSERT_EQUAL_STRING("Never", durationLabel(0).c_str());
  TEST_ASSERT_EQUAL_STRING("30 s", durationLabel(30).c_str());
  TEST_ASSERT_EQUAL_STRING("90 s", durationLabel(90).c_str());
  TEST_ASSERT_EQUAL_STRING("3 min", durationLabel(180).c_str());
}

void test_ignores_duplicate_batteries_and_fifth_slot() {
  Settings s = Settings::fromIni(Ini::parse(
      "[battery1]\nmac = aa:aa:aa:aa:aa:01\n[battery2]\nmac = AA:AA:AA:AA:AA:01\n"
      "[battery3]\nmac = aa:aa:aa:aa:aa:03\n[battery5]\nmac = aa:aa:aa:aa:aa:05\n"));
  TEST_ASSERT_EQUAL(2, s.batteries.size());
}

void test_round_trip_through_ini() {
  Settings s = Settings::fromIni(Ini::parse(kExample));
  Ini ini;
  s.toIni(ini);
  Settings again = Settings::fromIni(Ini::parse(ini.serialize()));
  TEST_ASSERT_EQUAL(s.interval_min, again.interval_min);
  TEST_ASSERT_EQUAL_STRING(s.timezone.c_str(), again.timezone.c_str());
  TEST_ASSERT_EQUAL(2, again.batteries.size());
  TEST_ASSERT_EQUAL_STRING("House", again.batteries[0].name.c_str());
  TEST_ASSERT_EQUAL_UINT8(1, again.batteries[0].addr_type);
  TEST_ASSERT_EQUAL(2, again.wifi.size());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 2.90f, again.alerts.cell_low_v);
  TEST_ASSERT_TRUE(again.mqtt.on_battery);
  TEST_ASSERT_EQUAL_STRING("pw", again.mqtt.pass.c_str());
}

void test_to_ini_keeps_unknown_keys_and_drops_removed_battery() {
  Ini ini = Ini::parse(std::string(kExample) + "\n[custom]\nnote = hello\n");
  Settings s = Settings::fromIni(ini);
  TEST_ASSERT_TRUE(s.removeBattery("C0:FF:EE:01:1A:2B"));
  s.toIni(ini);
  TEST_ASSERT_EQUAL_STRING("hello", ini.get("custom", "note").c_str());
  TEST_ASSERT_EQUAL_STRING("c0:ff:ee:00:3c:4d", ini.get("battery1", "mac").c_str());
  TEST_ASSERT_FALSE(ini.hasSection("battery2"));
}

void test_empty_wifi_list_writes_a_template() {
  Ini ini;
  Settings().toIni(ini);
  TEST_ASSERT_TRUE(ini.has("wifi", "ssid1"));
  TEST_ASSERT_EQUAL(0, Settings::fromIni(ini).wifi.size());
}

void test_add_battery_rules() {
  Settings s;
  for (int i = 0; i < kMaxBatteries; i++)
    TEST_ASSERT_TRUE(s.addBattery({"B" + std::to_string(i), "aa:aa:aa:aa:aa:0" + std::to_string(i), 0}));
  TEST_ASSERT_FALSE(s.addBattery({"B5", "aa:aa:aa:aa:aa:05", 0}));  // full
  Settings t;
  TEST_ASSERT_TRUE(t.addBattery({"X", "AA:BB:CC:DD:EE:FF", 0}));
  TEST_ASSERT_FALSE(t.addBattery({"Y", "aa:bb:cc:dd:ee:ff", 0}));  // already saved
  TEST_ASSERT_EQUAL(0, t.findBattery("aa:bb:cc:dd:ee:ff"));
  TEST_ASSERT_EQUAL_STRING("aa:bb:cc:dd:ee:ff", t.batteries[0].mac.c_str());
}

void test_wifi_add_update_full_replace() {
  Settings s;
  TEST_ASSERT_EQUAL(static_cast<int>(WifiAddResult::Added), static_cast<int>(s.addOrUpdateWifi("Home", "a")));
  TEST_ASSERT_EQUAL(static_cast<int>(WifiAddResult::Updated), static_cast<int>(s.addOrUpdateWifi("Home", "b")));
  TEST_ASSERT_EQUAL_STRING("b", s.wifi[0].pass.c_str());
  for (int i = 1; i < kMaxWifi; i++) s.addOrUpdateWifi("Net" + std::to_string(i), "p");
  TEST_ASSERT_EQUAL(kMaxWifi, s.wifi.size());
  TEST_ASSERT_EQUAL(static_cast<int>(WifiAddResult::Full), static_cast<int>(s.addOrUpdateWifi("Cafe", "c")));
  TEST_ASSERT_TRUE(s.replaceWifi(3, "Cafe", "c"));
  TEST_ASSERT_EQUAL_STRING("Cafe", s.wifi[3].ssid.c_str());
  TEST_ASSERT_FALSE(s.replaceWifi(99, "X", "y"));
}

void test_rank_known_networks() {
  std::vector<WifiEntry> known = {{"Home", "a"}, {"Van", "b"}, {"Hidden", "c"}};
  std::vector<std::pair<std::string, int>> visible = {{"Van", -80}, {"Home", -50}, {"Cafe", -40}, {"Home", -70}};
  std::vector<int> order = rankKnownNetworks(known, visible);
  TEST_ASSERT_EQUAL(3, order.size());
  TEST_ASSERT_EQUAL(0, order[0]);  // Home: strongest known
  TEST_ASSERT_EQUAL(1, order[1]);  // Van
  TEST_ASSERT_EQUAL(2, order[2]);  // Hidden: not seen, tried last
}

void test_nan_and_inf_use_defaults() {
  Settings s = Settings::fromIni(Ini::parse("[alerts]\ncell_low_v = nan\ncell_high_v = inf\n"));
  TEST_ASSERT_EQUAL_FLOAT(3.00f, s.alerts.cell_low_v);
  TEST_ASSERT_EQUAL_FLOAT(3.65f, s.alerts.cell_high_v);
}

void test_cell_limits_must_be_ordered() {
  Settings s = Settings::fromIni(Ini::parse("[alerts]\ncell_low_v = 3.8\ncell_high_v = 3.2\n"));
  TEST_ASSERT_EQUAL_FLOAT(3.00f, s.alerts.cell_low_v);
  TEST_ASSERT_EQUAL_FLOAT(3.65f, s.alerts.cell_high_v);
  s = Settings::fromIni(Ini::parse("[alerts]\ncell_low_v = 3.3\ncell_high_v = 3.3\n"));
  TEST_ASSERT_EQUAL_FLOAT(3.00f, s.alerts.cell_low_v);
  s = Settings::fromIni(Ini::parse("[alerts]\ncell_low_v = 2.8\ncell_high_v = 3.7\n"));
  TEST_ASSERT_EQUAL_FLOAT(2.80f, s.alerts.cell_low_v);
  TEST_ASSERT_EQUAL_FLOAT(3.70f, s.alerts.cell_high_v);
}

void test_theme_and_temp_unit_defaults_and_parse() {
  Settings d = Settings::fromIni(Ini::parse(""));
  TEST_ASSERT_TRUE(d.display.theme == ThemeId::Hud);
  TEST_ASSERT_TRUE(d.display.temp_unit == TempUnit::C);
  Settings s = Settings::fromIni(Ini::parse("[display]\ntheme = Meter\ntemp_unit = f\n"));
  TEST_ASSERT_TRUE(s.display.theme == ThemeId::Meter);
  TEST_ASSERT_TRUE(s.display.temp_unit == TempUnit::F);
  TEST_ASSERT_TRUE(Settings::fromIni(Ini::parse("[display]\ntheme = classic\n")).display.theme == ThemeId::Hud);  // removed
  Settings u = Settings::fromIni(Ini::parse("[display]\ntheme = glass\ntemp_unit = K\n"));
  TEST_ASSERT_TRUE(u.display.theme == ThemeId::Hud);
  TEST_ASSERT_TRUE(u.display.temp_unit == TempUnit::C);
}

void test_theme_and_temp_unit_round_trip() {
  Settings s;
  s.display.theme = ThemeId::Meter;
  s.display.temp_unit = TempUnit::F;
  s.touch_feedback = false;
  Ini ini;
  s.toIni(ini);
  TEST_ASSERT_EQUAL_STRING("meter", ini.get("display", "theme").c_str());
  TEST_ASSERT_EQUAL_STRING("F", ini.get("display", "temp_unit").c_str());
  Settings back = Settings::fromIni(Ini::parse(ini.serialize()));
  TEST_ASSERT_TRUE(back.display.theme == ThemeId::Meter);
  TEST_ASSERT_FALSE(back.touch_feedback);
  TEST_ASSERT_TRUE(back.display.temp_unit == TempUnit::F);
  Settings h;
  Ini ini2;
  h.toIni(ini2);
  TEST_ASSERT_EQUAL_STRING("hud", ini2.get("display", "theme").c_str());
  TEST_ASSERT_EQUAL_STRING("C", ini2.get("display", "temp_unit").c_str());
}

void test_neon_theme() {
  Settings s = Settings::fromIni(Ini::parse("[display]\ntheme = NEON\n"));
  TEST_ASSERT_TRUE(s.display.theme == ThemeId::Neon);
  Ini ini;
  s.toIni(ini);
  TEST_ASSERT_EQUAL_STRING("neon", ini.get("display", "theme").c_str());
  TEST_ASSERT_TRUE(nextTheme(ThemeId::Hud) == ThemeId::Neon);
  TEST_ASSERT_TRUE(nextTheme(ThemeId::Neon) == ThemeId::Meter);
  TEST_ASSERT_TRUE(nextTheme(ThemeId::Meter) == ThemeId::Nixie);
  TEST_ASSERT_TRUE(nextTheme(ThemeId::Nixie) == ThemeId::Matrix);
  TEST_ASSERT_TRUE(nextTheme(ThemeId::Matrix) == ThemeId::Hud);
  TEST_ASSERT_TRUE(Settings::fromIni(Ini::parse("[display]\ntheme = matrix\n")).display.theme == ThemeId::Matrix);
  TEST_ASSERT_EQUAL_STRING("Matrix", themeLabel(ThemeId::Matrix));
  TEST_ASSERT_TRUE(Settings::fromIni(Ini::parse("[display]\ntheme = nixie\n")).display.theme == ThemeId::Nixie);
  TEST_ASSERT_EQUAL_STRING("Nixie", themeLabel(ThemeId::Nixie));
  TEST_ASSERT_TRUE(Settings::fromIni(Ini::parse("[display]\ntheme = meter\n")).display.theme == ThemeId::Meter);
  TEST_ASSERT_EQUAL_STRING("meter", themeName(ThemeId::Meter));
  TEST_ASSERT_EQUAL_STRING("Meter", themeLabel(ThemeId::Meter));
  TEST_ASSERT_EQUAL_STRING("Neon", themeLabel(ThemeId::Neon));
  TEST_ASSERT_EQUAL_STRING("HUD", themeLabel(ThemeId::Hud));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_theme_and_temp_unit_defaults_and_parse);
  RUN_TEST(test_theme_and_temp_unit_round_trip);
  RUN_TEST(test_neon_theme);
  RUN_TEST(test_defaults_when_empty);
  RUN_TEST(test_reads_every_field);
  RUN_TEST(test_retired_off_after_s_is_dropped_on_save);
  RUN_TEST(test_clamps_and_falls_back);
  RUN_TEST(test_on_battery_defaults_and_values);
  RUN_TEST(test_power_steppers);
  RUN_TEST(test_expiry_covers_the_battery_period);
  RUN_TEST(test_duration_label);
  RUN_TEST(test_ignores_duplicate_batteries_and_fifth_slot);
  RUN_TEST(test_round_trip_through_ini);
  RUN_TEST(test_to_ini_keeps_unknown_keys_and_drops_removed_battery);
  RUN_TEST(test_empty_wifi_list_writes_a_template);
  RUN_TEST(test_add_battery_rules);
  RUN_TEST(test_wifi_add_update_full_replace);
  RUN_TEST(test_rank_known_networks);
  RUN_TEST(test_nan_and_inf_use_defaults);
  RUN_TEST(test_cell_limits_must_be_ordered);
  return UNITY_END();
}
