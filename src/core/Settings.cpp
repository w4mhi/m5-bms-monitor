#include "Settings.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cmath>
#include <cstdlib>

namespace bms {
namespace {

int toInt(const std::string& s, int def) {
  if (s.empty()) return def;
  char* end = nullptr;
  const long v = std::strtol(s.c_str(), &end, 10);
  return (end && *end == '\0') ? static_cast<int>(v) : def;
}

float toFloat(const std::string& s, float def) {
  if (s.empty()) return def;
  char* end = nullptr;
  const float v = std::strtof(s.c_str(), &end);
  return (end && *end == '\0' && std::isfinite(v)) ? v : def;
}

bool toBool(const std::string& s, bool def) {
  std::string l;
  for (char c : s) l += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  if (l == "true" || l == "1" || l == "yes" || l == "on") return true;
  if (l == "false" || l == "0" || l == "no" || l == "off") return false;
  return def;
}

int clampi(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }
float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }

std::string fmt2(float v) {
  char b[16];
  std::snprintf(b, sizeof b, "%.2f", v);
  return b;
}

const char* boolStr(bool b) { return b ? "true" : "false"; }

std::string lower(const std::string& s) {
  std::string l;
  for (char c : s) l += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return l;
}

}  // namespace

std::string normalizeMac(const std::string& mac) {
  std::string out;
  for (char c : mac) out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

const char* themeName(ThemeId t) {
  switch (t) {
    case ThemeId::Neon: return "neon";
    case ThemeId::Meter: return "meter";
    case ThemeId::Nixie: return "nixie";
    case ThemeId::Matrix: return "matrix";
    case ThemeId::Hud: break;
  }
  return "hud";
}

const char* themeLabel(ThemeId t) {
  switch (t) {
    case ThemeId::Neon: return "Neon";
    case ThemeId::Meter: return "Meter";
    case ThemeId::Nixie: return "Nixie";
    case ThemeId::Matrix: return "Matrix";
    case ThemeId::Hud: break;
  }
  return "HUD";
}

ThemeId nextTheme(ThemeId t) {
  switch (t) {
    case ThemeId::Hud: return ThemeId::Neon;
    case ThemeId::Neon: return ThemeId::Meter;
    case ThemeId::Meter: return ThemeId::Nixie;
    case ThemeId::Nixie: return ThemeId::Matrix;
    case ThemeId::Matrix: break;
  }
  return ThemeId::Hud;
}

const char* tempUnitName(TempUnit u) { return u == TempUnit::F ? "F" : "C"; }

Settings Settings::fromIni(const Ini& ini) {
  Settings s;
  s.interval_min = clampi(toInt(ini.get("general", "interval_min"), s.interval_min), 1, 60);
  const std::string tz = ini.get("general", "timezone");
  if (!tz.empty()) s.timezone = tz;
  s.mute = toBool(ini.get("general", "mute"), s.mute);
  s.touch_feedback = toBool(ini.get("general", "touch_feedback"), s.touch_feedback);

  DisplaySettings& d = s.display;
  d.brightness_pct = clampi(toInt(ini.get("display", "brightness"), d.brightness_pct), 5, 100);
  d.dim_after_s = clampi(toInt(ini.get("display", "dim_after_s"), d.dim_after_s), 0, 86400);
  OnBatterySettings& o = s.on_battery;
  o.dim_after_s = clampi(toInt(ini.get("on_battery", "dim_after_s"), o.dim_after_s), 0, 86400);
  o.sleep_after_s = clampi(toInt(ini.get("on_battery", "sleep_after_s"), o.sleep_after_s), 30, 86400);
  o.read_min = clampi(toInt(ini.get("on_battery", "read_min"), o.read_min), 1, 60);
  o.tap_mg = clampi(toInt(ini.get("on_battery", "tap_mg"), o.tap_mg), 20, 1000);
  o.wake_dim = lower(ini.get("on_battery", "wake_screen", "dim")) != "off";

  const std::string theme = lower(ini.get("display", "theme"));
  d.theme = ThemeId::Hud;
  for (ThemeId t : {ThemeId::Neon, ThemeId::Meter, ThemeId::Nixie, ThemeId::Matrix})
    if (theme == themeName(t)) d.theme = t;
  d.temp_unit = lower(ini.get("display", "temp_unit")) == "f" ? TempUnit::F : TempUnit::C;

  AlertLimits& a = s.alerts;
  a.soc_low_pct = clampi(toInt(ini.get("alerts", "soc_low_pct"), a.soc_low_pct), 0, 100);
  a.cell_low_v = clampf(toFloat(ini.get("alerts", "cell_low_v"), a.cell_low_v), 2.0f, 4.5f);
  a.cell_high_v = clampf(toFloat(ini.get("alerts", "cell_high_v"), a.cell_high_v), 2.0f, 4.5f);
  if (a.cell_low_v >= a.cell_high_v) {
    a.cell_low_v = AlertLimits().cell_low_v;
    a.cell_high_v = AlertLimits().cell_high_v;
  }
  a.cell_spread_mv = clampi(toInt(ini.get("alerts", "cell_spread_mv"), a.cell_spread_mv), 5, 1000);
  a.temp_high_c = clampi(toInt(ini.get("alerts", "temp_high_c"), a.temp_high_c), 0, 100);
  a.missed_polls = clampi(toInt(ini.get("alerts", "missed_polls"), a.missed_polls), 1, 20);

  for (int i = 1; i <= kMaxBatteries; i++) {
    const std::string sec = "battery" + std::to_string(i);
    const std::string mac = normalizeMac(ini.get(sec, "mac"));
    if (mac.empty() || s.findBattery(mac) >= 0) continue;
    BatteryEntry b;
    b.mac = mac;
    b.name = ini.get(sec, "name", mac);
    b.addr_type = static_cast<uint8_t>(clampi(toInt(ini.get(sec, "addr_type"), 0), 0, 1));
    s.batteries.push_back(b);
  }

  for (int i = 1; i <= kMaxWifi; i++) {
    const std::string n = std::to_string(i);
    const std::string ssid = ini.get("wifi", "ssid" + n);
    if (!ssid.empty()) s.wifi.push_back({ssid, ini.get("wifi", "pass" + n)});
  }

  MqttSettings& m = s.mqtt;
  m.enabled = toBool(ini.get("mqtt", "enabled"), m.enabled);
  m.host = ini.get("mqtt", "host");
  m.port = static_cast<uint16_t>(clampi(toInt(ini.get("mqtt", "port"), m.port), 1, 65535));
  m.user = ini.get("mqtt", "user");
  m.pass = ini.get("mqtt", "pass");
  m.on_battery = toBool(ini.get("mqtt", "on_battery"), m.on_battery);
  return s;
}

void Settings::toIni(Ini& ini) const {
  ini.set("general", "interval_min", std::to_string(interval_min));
  ini.set("general", "timezone", timezone);
  ini.set("general", "mute", boolStr(mute));
  ini.set("general", "touch_feedback", boolStr(touch_feedback));

  ini.set("display", "brightness", std::to_string(display.brightness_pct));
  ini.set("display", "dim_after_s", std::to_string(display.dim_after_s));
  ini.removeKey("display", "off_after_s");  // retired: the screen never turns off on its own on USB
  ini.set("display", "theme", themeName(display.theme));
  ini.set("display", "temp_unit", tempUnitName(display.temp_unit));

  ini.set("on_battery", "dim_after_s", std::to_string(on_battery.dim_after_s));
  ini.set("on_battery", "sleep_after_s", std::to_string(on_battery.sleep_after_s));
  ini.set("on_battery", "read_min", std::to_string(on_battery.read_min));
  ini.set("on_battery", "tap_mg", std::to_string(on_battery.tap_mg));
  ini.set("on_battery", "wake_screen", on_battery.wake_dim ? "dim" : "off");

  ini.set("alerts", "soc_low_pct", std::to_string(alerts.soc_low_pct));
  ini.set("alerts", "cell_low_v", fmt2(alerts.cell_low_v));
  ini.set("alerts", "cell_high_v", fmt2(alerts.cell_high_v));
  ini.set("alerts", "cell_spread_mv", std::to_string(alerts.cell_spread_mv));
  ini.set("alerts", "temp_high_c", std::to_string(alerts.temp_high_c));
  ini.set("alerts", "missed_polls", std::to_string(alerts.missed_polls));

  for (int i = 1; i <= kMaxWifi; i++) {
    ini.removeKey("wifi", "ssid" + std::to_string(i));
    ini.removeKey("wifi", "pass" + std::to_string(i));
  }
  if (wifi.empty()) {
    ini.set("wifi", "ssid1", "");
    ini.set("wifi", "pass1", "");
  }
  for (size_t i = 0; i < wifi.size(); i++) {
    ini.set("wifi", "ssid" + std::to_string(i + 1), wifi[i].ssid);
    ini.set("wifi", "pass" + std::to_string(i + 1), wifi[i].pass);
  }

  ini.set("mqtt", "enabled", boolStr(mqtt.enabled));
  ini.set("mqtt", "host", mqtt.host);
  ini.set("mqtt", "port", std::to_string(mqtt.port));
  ini.set("mqtt", "user", mqtt.user);
  ini.set("mqtt", "pass", mqtt.pass);
  ini.set("mqtt", "on_battery", boolStr(mqtt.on_battery));

  for (int i = 1; i <= kMaxBatteries; i++) ini.removeSection("battery" + std::to_string(i));
  for (size_t i = 0; i < batteries.size(); i++) {
    const std::string sec = "battery" + std::to_string(i + 1);
    ini.set(sec, "name", batteries[i].name);
    ini.set(sec, "mac", batteries[i].mac);
    ini.set(sec, "addr_type", std::to_string(batteries[i].addr_type));
  }
}

int Settings::expireS() const {
  return 3 * (mqtt.on_battery ? std::max(readPeriodS(true), readPeriodS(false)) : readPeriodS(true));
}

void Settings::stepPower(PowerItem item, int dir) {
  static const std::vector<int> kDim = {15, 30, 60, 120, 300, 600, 0};  // 0 = never, after the longest
  static const std::vector<int> kSleep = {30, 60, 120, 180, 300, 600, 1800};
  static const std::vector<int> kRead = {1, 2, 5, 10, 15, 30, 60};
  static const std::vector<int> kTap = {20, 30, 40, 50, 60, 75, 100, 120, 150, 200, 300, 500};
  const bool dim = item == PowerItem::DimUsb || item == PowerItem::DimBattery;
  const std::vector<int>& steps = dim                                  ? kDim
                                  : item == PowerItem::SleepBattery ? kSleep
                                  : item == PowerItem::TapStrength  ? kTap
                                                                    : kRead;
  int& v = item == PowerItem::DimUsb         ? display.dim_after_s
           : item == PowerItem::DimBattery   ? on_battery.dim_after_s
           : item == PowerItem::SleepBattery ? on_battery.sleep_after_s
           : item == PowerItem::TapStrength  ? on_battery.tap_mg
                                             : on_battery.read_min;
  const auto rank = [dim](int x) { return dim && x == 0 ? 1000000 : x; };
  const int now = rank(v);
  if (dir > 0) {
    for (int x : steps)
      if (rank(x) > now) {
        v = x;
        return;
      }
  } else {
    for (size_t i = steps.size(); i-- > 0;)
      if (rank(steps[i]) < now) {
        v = steps[i];
        return;
      }
  }
}

std::string durationLabel(int seconds) {
  if (seconds <= 0) return "Never";
  return seconds % 60 ? std::to_string(seconds) + " s" : std::to_string(seconds / 60) + " min";
}

int Settings::findBattery(const std::string& mac) const {
  const std::string m = normalizeMac(mac);
  for (size_t i = 0; i < batteries.size(); i++)
    if (batteries[i].mac == m) return static_cast<int>(i);
  return -1;
}

bool Settings::addBattery(const BatteryEntry& b) {
  if (static_cast<int>(batteries.size()) >= kMaxBatteries || findBattery(b.mac) >= 0) return false;
  BatteryEntry copy = b;
  copy.mac = normalizeMac(b.mac);
  batteries.push_back(copy);
  return true;
}

bool Settings::removeBattery(const std::string& mac) {
  const int i = findBattery(mac);
  if (i < 0) return false;
  batteries.erase(batteries.begin() + i);
  return true;
}

WifiAddResult Settings::addOrUpdateWifi(const std::string& ssid, const std::string& pass) {
  for (auto& w : wifi)
    if (w.ssid == ssid) {
      w.pass = pass;
      return WifiAddResult::Updated;
    }
  if (static_cast<int>(wifi.size()) >= kMaxWifi) return WifiAddResult::Full;
  wifi.push_back({ssid, pass});
  return WifiAddResult::Added;
}

bool Settings::replaceWifi(size_t index, const std::string& ssid, const std::string& pass) {
  if (index >= wifi.size()) return false;
  wifi[index] = {ssid, pass};
  return true;
}

std::vector<int> rankKnownNetworks(const std::vector<WifiEntry>& known,
                                   const std::vector<std::pair<std::string, int>>& visible) {
  std::vector<std::pair<std::string, int>> sorted = visible;
  std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
  std::vector<int> order;
  auto add = [&order](int i) {
    if (std::find(order.begin(), order.end(), i) == order.end()) order.push_back(i);
  };
  for (const auto& v : sorted)
    for (size_t i = 0; i < known.size(); i++)
      if (known[i].ssid == v.first) add(static_cast<int>(i));
  for (size_t i = 0; i < known.size(); i++) add(static_cast<int>(i));
  return order;
}

}  // namespace bms
