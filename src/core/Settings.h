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

enum class ThemeId : uint8_t { Hud, Neon, Classic, Meter, Nixie, Matrix };  // Classic: Core2 only; from Meter on: Tab5 only
enum class TempUnit : uint8_t { C, F };
const char* themeName(ThemeId t);      // "hud", "neon", "classic", "meter", "nixie", "matrix"
const char* themeLabel(ThemeId t);     // "HUD", "Neon", "Classic", "Meter", "Nixie", "Matrix"
ThemeId nextTheme(ThemeId t);          // Hud -> Neon -> Classic -> Meter -> Nixie -> Matrix -> Hud
const char* tempUnitName(TempUnit u);  // "C", "F"

struct DisplaySettings {
  int brightness_pct = 60;
  int dim_after_s = 120;  // 0 = never
  ThemeId theme = ThemeId::Hud;
  TempUnit temp_unit = TempUnit::C;
};

enum class WifiAddResult { Added, Updated, Full };

struct Settings {
  int interval_min = 5;
  std::string timezone = "PST8PDT,M3.2.0,M11.1.0";
  bool mute = false;
  DisplaySettings display;
  AlertLimits alerts;
  std::vector<BatteryEntry> batteries;
  std::vector<WifiEntry> wifi;
  MqttSettings mqtt;

  static Settings fromIni(const Ini& ini);
  void toIni(Ini& ini) const;  // updates known keys, keeps the rest

  int findBattery(const std::string& mac) const;
  bool addBattery(const BatteryEntry& b);  // false when full or already saved
  bool removeBattery(const std::string& mac);

  WifiAddResult addOrUpdateWifi(const std::string& ssid, const std::string& pass);
  bool replaceWifi(size_t index, const std::string& ssid, const std::string& pass);
};

std::string normalizeMac(const std::string& mac);

// Indexes into `known`: networks seen now, strongest first, then the ones not seen
// (they may be hidden SSIDs).
std::vector<int> rankKnownNetworks(const std::vector<WifiEntry>& known,
                                   const std::vector<std::pair<std::string, int>>& visible);

}  // namespace bms
