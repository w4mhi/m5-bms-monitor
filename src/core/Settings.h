#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include "Ini.h"

namespace bms {

constexpr int kMaxBatteries = 4;
constexpr int kMaxWifi = 8;

struct BatteryEntry {
  std::string name;
  std::string mac;  // lower case, "aa:bb:cc:dd:ee:ff"
  uint8_t addr_type = 0;  // 0 public, 1 random
};

struct WifiEntry {
  std::string ssid;
  std::string pass;
};

struct AlertLimits {
  int soc_low_pct = 20;
  float cell_low_v = 3.00f;
  float cell_high_v = 3.65f;
  int cell_spread_mv = 100;
  int temp_high_c = 50;
  int missed_polls = 2;
};

struct MqttSettings {
  bool enabled = false;
  std::string host;
  uint16_t port = 1883;
  std::string user;
  std::string pass;
  bool on_battery = false;
};

enum class ThemeId : uint8_t { Hud, Neon, Meter, Nixie, Matrix };
enum class TempUnit : uint8_t { C, F };
const char* themeName(ThemeId t);      // "hud", "neon", "meter", "nixie", "matrix"
const char* themeLabel(ThemeId t);     // "HUD", "Neon", "Meter", "Nixie", "Matrix"
ThemeId nextTheme(ThemeId t);          // Hud -> Neon -> Meter -> Nixie -> Matrix -> Hud
const char* tempUnitName(TempUnit u);  // "C", "F"

struct DisplaySettings {
  int brightness_pct = 60;
  int dim_after_s = 120;  // on USB; 0 = never
  ThemeId theme = ThemeId::Hud;
  TempUnit temp_unit = TempUnit::C;
};

// On the device's own battery.
struct OnBatterySettings {
  int dim_after_s = 60;     // 0 = never
  int sleep_after_s = 180;
  int read_min = 10;        // minutes between readings
  int tap_mg = 75;          // the jolt that wakes a sleeping Tab5: higher = a firmer tap
  bool wake_dim = true;     // the screen while it wakes to read: dimmed, or off
};

// The steppers of the power settings; Action::PowerDown and PowerUp carry one as their argument.
enum class PowerItem : uint8_t { DimUsb, DimBattery, SleepBattery, ReadBattery, TapStrength };

enum class WifiAddResult { Added, Updated, Full };

struct Settings {
  int interval_min = 5;  // on USB
  std::string timezone = "PST8PDT,M3.2.0,M11.1.0";
  bool mute = false;
  bool touch_feedback = true;  // a short buzz (Core2) or click (Tab5) on each press
  DisplaySettings display;
  OnBatterySettings on_battery;
  AlertLimits alerts;
  std::vector<BatteryEntry> batteries;
  std::vector<WifiEntry> wifi;
  MqttSettings mqtt;

  static Settings fromIni(const Ini& ini);
  void toIni(Ini& ini) const;  // updates known keys, keeps the rest

  int readPeriodS(bool onUsb) const { return 60 * (onUsb ? interval_min : on_battery.read_min); }
  int expireS() const;  // MQTT: how long a reading counts, 3 times the longest period in which one is published
  void stepPower(PowerItem item, int dir);  // to the next or previous value on offer

  int findBattery(const std::string& mac) const;
  bool addBattery(const BatteryEntry& b);  // false when full or already saved
  bool removeBattery(const std::string& mac);

  WifiAddResult addOrUpdateWifi(const std::string& ssid, const std::string& pass);
  bool replaceWifi(size_t index, const std::string& ssid, const std::string& pass);
};

std::string durationLabel(int seconds);  // "Never" (0), "30 s", "3 min"
std::string normalizeMac(const std::string& mac);

// Indexes into `known`: networks seen now, strongest first, then the ones not seen
// (they may be hidden SSIDs).
std::vector<int> rankKnownNetworks(const std::vector<WifiEntry>& known,
                                   const std::vector<std::pair<std::string, int>>& visible);

}  // namespace bms
