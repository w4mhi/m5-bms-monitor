#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "core/AlertEngine.h"
#include "core/BatteryReading.h"
#include "core/DemoData.h"
#include "core/Settings.h"
#include "hw/BmsScanner.h"

namespace bms::ui {

enum class Screen { View, Pair, Settings, Alerts };

constexpr int kPowerPage = 2;  // Model::settingsPage: dimming, sleep and readings on battery

enum class Action {
  None, OpenDetail, OpenPair, OpenAlerts,
  StartScan, ToggleShowAll, AddFound, RemoveBattery,
  IntervalDown, IntervalUp, BrightnessDown, BrightnessUp, ToggleMqtt, ToggleMute, ToggleTouchFeedback, StartPortal,
  LimitDown, LimitUp,
  ToggleCells, NextTheme, ToggleTempUnit, SettingsNextPage,
  PowerDown, PowerUp, ToggleWakeScreen, OpenPower,  // PowerDown and PowerUp: arg = PowerItem
  GoOverview, GoSettings, PollNow, CloseSetup  // the Tab5's tab bar: the Core2 has buttons for these
};

struct Hit {
  int x, y, w, h;
  Action action;
  int arg;
};

// A battery cell that pulses (Neon), as a full frame drew it: a pulse-only frame redraws just these cells.
struct PulseCell {
  int x, y, w, h;
  uint16_t col;  // the battery colour: the cell is drawn in blend565(neon::kTrack, col, level)
};

struct BatteryView {
  BatteryEntry entry;
  bool hasReading = false;
  BatteryReading reading;
  uint32_t ageS = 0;
  bool stale = false;  // the last poll failed
  AlertState alerts;
  int8_t rssi = 0;  // Bluetooth signal of the last poll, 0 = unknown
};

struct StatusView {
  std::string clock = "--:--";
  bool clockValid = false;
  bool wifi = false;
  bool mqttEnabled = false;
  bool mqttConnected = false;
  int deviceBatteryPct = 0;
  bool onUsb = true;
  int nextPollS = 0;
  bool sdOk = true;
  SetupView setup;  // the setup screen shows when mode != Off: the open portal, or `demo banner` (setupView)
  std::string busy;  // "Reading ECO1A2B" while polling
  int wifiRssi = 0;  // 0 = not connected
};

struct Model {
  Screen screen = Screen::View;
  int view = 0;            // 0 = overview, i + 1 = battery i (view::nextView/prevView)
  bool blinkOn = true;  // draw discharge (Down) marks this frame: view::blinkOn, forced on for shot
  int pulse = -1;  // Neon charging pulse (view::framePulse): -1 the resting level, else 0..255
  bool cellsPage = false;  // single view: cells page instead of the gauge
  int settingsPage = 0;    // 0 to kPowerPage; the Tab5 has all but the power page on page 0
  bool demo = false;       // batteries come from `demo <n>` (also `demo 0`: none)
  bool confirmRemove = false;
  std::vector<BatteryView> batteries;
  StatusView status;
  const Settings* settings = nullptr;
  ThemeId theme = ThemeId::Hud;  // the theme to draw (the setting, or demo theme)
  TempUnit unit = TempUnit::C;   // the unit to draw temperatures in (the setting, or demo unit)
  std::vector<FoundDevice> found;
  bool scanned = false;
  bool showAll = false;
  std::string ip;
};

}  // namespace bms::ui
