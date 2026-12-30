#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include "core/AlertEngine.h"
#include "core/BatteryReading.h"
#include "core/FrameStats.h"
#include "core/LowBattery.h"
#include "core/Settings.h"
#include "hw/MqttPublisher.h"
#include "hw/Portal.h"
#include "hw/PowerManager.h"
#include "hw/SettingsStore.h"
#include "hw/WifiManager.h"
#include "ui/ActiveUi.h"
#include "ui/Ui.h"

namespace bms {

struct BatteryState {
  bool hasReading = false;
  bool stale = false;
  int64_t readingEpoch = 0;
  BatteryReading reading;
  AlertState alerts;
  int8_t rssi = 0;
};

class App {
 public:
  void setup();
  void loop();

 private:
  SettingsStore store_;
  Settings settings_;
  PowerManager power_;
  WifiManager wifi_;
  Portal portal_;
  MqttPublisher mqtt_;
  ui::ActiveUi ui_;
  ui::Model model_;
  std::map<std::string, BatteryState> states_;  // by MAC
  uint32_t pollDoneMs_ = 0;
  int64_t nextPollEpoch_ = 0;
  bool pollRequested_ = false;
  static constexpr uint32_t kPulseFrameMs = 125;
  bool animating_ = false;
  bool forceBlinkOn_ = false;  // shot: render with the blink phase on
  bool freezePulse_ = false;   // shot: render the Neon pulse at its resting level (view::framePulse)
  bool visibleCharging() const;
  bool dirty_ = true;
  bool csvOk_ = true;
  bool ntpStarted_ = false;
  bool portalWasActive_ = false;
  bool pressShown_ = false;        // a touched area is lit up (Tab5) until its release
  bool waitRelease_ = false;       // touch wake: ignore input until the finger is up
  bool settingsDirty_ = false;     // stepper changes not yet saved
  uint32_t settingsChangedMs_ = 0;
  WakeReason wake_ = WakeReason::ColdBoot;
  uint32_t lastRenderMs_ = 0;       // start of the last frame, full or pulse-only
  uint32_t lastFullRenderMs_ = 0;   // start of the last full frame
  view::Shown lastFullShown_;       // and what it showed (view::pulseOnlyFrame)
  bool lastFramePulseOnly_ = false;  // `shot raw` says which kind of frame it dumps
  FrameStats frameStats_;       // render() times of full frames
  FrameStats tickFrameStats_;   // of frames where only time had passed (renderTick)
  FrameStats pulseFrameStats_;  // and of pulse-only frames (renderPulse)
  bool ignoringWakeTouch_ = false;  // the press that wakes the screen must not act as a tap
  uint32_t wakeTouchMs_ = 0;
  LowBattery lowBat_;  // the low-battery rule (core/LowBattery.h); its count is retained across deep sleep
  std::optional<int> lowBatSim_;  // power sim <0-100>: the battery % only the low-battery rule sees; this boot only
  // The `demo` overrides (src/core/DemoData.h parseDemoCommand): this boot only, none is saved.
  std::optional<int> demoCount_;          // demo <0-4>: that many fake batteries, no polls; empty when demo is off
  std::optional<ThemeId> themeOverride_;  // demo theme
  ThemeId themeShown() const {
    return themeOverride_.value_or(settings_.display.theme);
  }
  std::optional<TempUnit> unitOverride_;  // demo unit
  websetup::Mode demoSetup_ = websetup::Mode::Off;  // demo banner: the setup screen with placeholders, no portal
  std::optional<int> pulseOverride_;      // demo pulse: the Neon pulse held at this level (0..255)
  bool screenWasOn_ = true;
  bool screenWasFull_ = true;
  uint32_t splashShownMs_ = 0;       // cold boot: when the startup screen went up
  bool splashOnScreen_ = false;      // the startup screen is the last frame drawn (no render() since)
  static constexpr uint32_t kSplashHoldMs = 15000;
  bool splashHeld_ = false;          // console `splash`: render() draws nothing until the hold ends or any input
  uint32_t splashHoldUntilMs_ = 0;

  // App.cpp
  void pollAll(bool allowNet = true);
  void publishAll(const std::string& iso);
  void checkPower();
  void enterSleep(int64_t secs);
  bool netAllowed() const;
  void connectNetwork(uint32_t timeoutMs);
  void startSetup(websetup::Mode mode);  // home falls back to the hotspot when it cannot open
  void saveSettings();         // now
  void touchSettings();        // debounced
  void flushSettings();
  void syncStates();
  void saveRetained();
  bool restoreRetained(int64_t& nextPoll);
  void registerCommands();
  // AppUi.cpp
  void handleInput();
  void confirmPress(bool touchPressed);
  void handleAction(ui::Action action, int arg);
  void goOverview();  // the first view, no cells page, nothing armed
  void back();
  void stepView(int dir);
  void openMenu();
  void closeMenu();
  void closeSetup();  // CLOSE on the setup screen: ends `demo banner`, else stops the portal
  void adjustLimit(int index, int dir);
  void render();               // a full frame; draws nothing while the console `splash` hold is on
  bool renderTick();  // a frame where only time has passed; false when it takes a full one
  void renderPulse();          // a pulse-only frame (view::pulseOnlyFrame), else a full one
  view::Shown shown() const;   // what a frame would show now
  int pulseAt(uint32_t ms) const;  // Model::pulse for a frame at ms (view::framePulse)
  void showSplash(const std::string& status);  // the startup screen; ui_.begin() must have run
  void endSplashHold();        // ends the console `splash` hold: input, `ui` and `demo` call it
  bool splashHeld();           // ends the console `splash` hold once its 15 s are up
  void updateModel(uint32_t nowMs);
};

}  // namespace bms
