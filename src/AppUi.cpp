#include <M5Unified.h>
#include <algorithm>
#include "App.h"
#include "core/DemoData.h"
#include "core/ViewMath.h"
#include "hw/Board.h"
#include "hw/BmsScanner.h"
#include "hw/TimeSync.h"

namespace bms {
namespace {

constexpr int kIntervals[] = {1, 2, 5, 10, 15, 30, 60};

int stepInterval(int current, int dir) {
  constexpr int n = sizeof(kIntervals) / sizeof(kIntervals[0]);
  if (dir > 0) {
    for (int v : kIntervals)
      if (v > current) return v;
    return kIntervals[n - 1];
  }
  for (int i = n - 1; i >= 0; i--)
    if (kIntervals[i] < current) return kIntervals[i];
  return kIntervals[0];
}

}  // namespace

void App::handleInput() {
  if (waitRelease_) {  // the touch that woke the device must not act as a tap
    if (M5.Touch.getCount() == 0) waitRelease_ = false;
    return;
  }
  const bool touchPressed = M5.Touch.getCount() > 0 && M5.Touch.getDetail().wasPressed();
  const bool anyPress = touchPressed || M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || M5.BtnC.wasPressed();
  if (anyPress) {
    // The first touch only brightens a dimmed or dark screen, or only ends a held startup screen: the touch areas under it are
    // those of the last frame rendered before it.
    if (!power_.screenFull() || splashHeld()) {
      ignoringWakeTouch_ = true;
      wakeTouchMs_ = millis();
    }
    // A press alone changes nothing on a lit screen: the frame comes with its action. Drawing here would delay that.
    if (ignoringWakeTouch_) endSplashHold();
    power_.noteActivity();
  }
  if (ignoringWakeTouch_) {
    if (millis() - wakeTouchMs_ < 800) return;
    ignoringWakeTouch_ = false;
  }
  if (pressShown_ && (M5.Touch.getCount() == 0 || M5.Touch.getDetail().wasReleased())) {
    pressShown_ = false;
    dirty_ = true;
  }
  if (anyPress) confirmPress(touchPressed);
  if (model_.status.setup.mode != websetup::Mode::Off) {  // the setup screen: CLOSE (middle) only, no taps
    if (M5.BtnB.wasClicked()) closeSetup();
    if (M5.Touch.getCount() > 0) {  // the Tab5 draws CLOSE as a touch area
      const auto& t = M5.Touch.getDetail();
      if (t.wasClicked() && ui_.hitAt(t.x, t.y).action == ui::Action::CloseSetup) closeSetup();
    }
    return;
  }
  const bool onView = model_.screen == ui::Screen::View;
  if (M5.BtnA.wasClicked()) {
    if (onView) stepView(-1);
    else back();
  }
  if (M5.BtnC.wasClicked()) {
    if (onView) stepView(1);
    else if (model_.screen == ui::Screen::Settings) handleAction(ui::Action::SettingsNextPage, 0);
  }
  if (M5.BtnB.wasHold() && onView) {  // fires once, 1 s into the press; no click follows the release
    if (settings_.touch_feedback) board::touchFeedback();
    pollRequested_ = true;
  }
  if (M5.BtnB.wasClicked()) {
    if (onView) openMenu();
    else closeMenu();
  }
  if (M5.Touch.getCount() > 0) {
    const auto& t = M5.Touch.getDetail();
    if (t.wasClicked() && t.y < M5.Display.height()) {
      const ui::Hit hit = ui_.hitAt(t.x, t.y);
      handleAction(hit.action, hit.arg);
    }
  }
}

// Lights up what was touched (Tab5) and buzzes or clicks, only where a press does something.
void App::confirmPress(bool touchPressed) {
  const bool setup = model_.status.setup.mode != websetup::Mode::Off;
  const bool menuNext = model_.screen == ui::Screen::View || model_.screen == ui::Screen::Settings;
  bool acts = M5.BtnB.wasPressed() || (!setup && (M5.BtnA.wasPressed() || (M5.BtnC.wasPressed() && menuNext)));
  if (touchPressed) {
    const auto& t = M5.Touch.getDetail();
    const ui::Hit hit = t.y < M5.Display.height() ? ui_.hitAt(t.x, t.y) : ui::Hit{0, 0, 0, 0, ui::Action::None, 0};
    if (hit.action != ui::Action::None && (!setup || hit.action == ui::Action::CloseSetup)) {
      acts = true;
      pressShown_ = ui_.showPress(hit);
    }
  }
  if (acts && settings_.touch_feedback) board::touchFeedback();
}

void App::handleAction(ui::Action a, int arg) {
  using ui::Action;
  using ui::Screen;
  Settings& s = settings_;
  // Demo batteries must not touch the real settings or the radio. Also blocks Pair in `demo 0`: its TAP TO PAIR is OpenPair.
  // A scan is blocked too, so `ui pair` in a demo cannot reach one.
  const bool realOnly = a == Action::RemoveBattery || a == Action::AddFound || a == Action::OpenPair || a == Action::StartPortal ||
                        a == Action::StartScan;
  if (demoCount_.has_value() && realOnly) return;
  if (demoSetup_ != websetup::Mode::Off && a == Action::StartPortal) return;  // a real page behind the placeholders could not be reached
  switch (a) {
    case Action::None:
      return;
    case Action::OpenDetail:
      model_.view = arg + 1;
      model_.cellsPage = false;
      model_.confirmRemove = false;
      model_.screen = Screen::View;
      break;
    case Action::OpenPair:
      model_.screen = Screen::Pair;
      model_.found.clear();
      model_.scanned = false;
      break;
    case Action::OpenAlerts:
      model_.screen = Screen::Alerts;
      break;
    case Action::ToggleShowAll:
      model_.showAll = !model_.showAll;
      if (!model_.scanned || demoCount_.has_value()) break;  // a demo never rescans either
      [[fallthrough]];
    case Action::StartScan:
      model_.status.busy = "Scanning";
      render();
      model_.found = scanForBatteries(6000, !model_.showAll);
      model_.scanned = true;
      model_.status.busy.clear();
      break;
    case Action::AddFound:
      if (arg >= 0 && arg < static_cast<int>(model_.found.size())) {
        const FoundDevice& f = model_.found[arg];
        std::string name;
        for (char ch : f.name)
          if (static_cast<unsigned char>(ch) >= 0x20 && ch != 0x7F) name += ch;
        if (s.addBattery({name.empty() ? f.mac : name, f.mac, f.addr_type})) {
          saveSettings();
          syncStates();
          pollRequested_ = true;
          goOverview();
        }
      }
      break;
    case Action::RemoveBattery:
      if (!model_.confirmRemove) {
        model_.confirmRemove = true;
        break;
      }
      if (arg >= 0 && arg < static_cast<int>(s.batteries.size())) {
        s.removeBattery(s.batteries[arg].mac);
        saveSettings();
        syncStates();
      }
      goOverview();
      ignoringWakeTouch_ = true;  // the finger that tapped CONFIRM must not hit what lands under it
      wakeTouchMs_ = millis();
      break;
    case Action::IntervalDown:
    case Action::IntervalUp: {
      s.interval_min = stepInterval(s.interval_min, a == Action::IntervalUp ? 1 : -1);
      touchSettings();  // loop() brings the next reading forward if it is now too far away
      break;
    }
    case Action::PowerDown:
    case Action::PowerUp:
      s.stepPower(static_cast<PowerItem>(arg), a == Action::PowerUp ? 1 : -1);
      touchSettings();
      break;
    case Action::ToggleWakeScreen:
      s.on_battery.wake_dim = !s.on_battery.wake_dim;
      touchSettings();
      break;
    case Action::OpenPower:
      model_.settingsPage = ui::kPowerPage;
      break;
    case Action::BrightnessDown:
      s.display.brightness_pct = s.display.brightness_pct > 10 ? s.display.brightness_pct - 10 : 5;
      touchSettings();
      break;
    case Action::BrightnessUp:
      s.display.brightness_pct = s.display.brightness_pct < 10 ? 10 : std::min(100, s.display.brightness_pct + 10);
      touchSettings();
      break;
    case Action::ToggleMqtt:
      s.mqtt.enabled = !s.mqtt.enabled;
      saveSettings();
      if (s.mqtt.enabled) connectNetwork(10000);  // gated by netAllowed()
      else mqtt_.disconnect();
      break;
    case Action::ToggleMute:
      s.mute = !s.mute;
      saveSettings();
      break;
    case Action::ToggleTouchFeedback:
      s.touch_feedback = !s.touch_feedback;
      saveSettings();
      break;
    case Action::StartPortal:
      startSetup(websetup::chooseMode(wifi_.connected()));
      break;
    case Action::LimitDown:
      adjustLimit(arg, -1);
      touchSettings();
      break;
    case Action::LimitUp:
      adjustLimit(arg, 1);
      touchSettings();
      break;
    case Action::ToggleCells:
      model_.cellsPage = !model_.cellsPage;
      model_.confirmRemove = false;
      break;
    case Action::NextTheme:  // steps from the theme on screen, so a tap also ends a demo theme
      s.display.theme = nextTheme(themeShown());
      themeOverride_.reset();
      touchSettings();
      break;
    case Action::ToggleTempUnit:  // steps from the unit on screen, so a tap also ends a demo unit
      s.display.temp_unit = unitOverride_.value_or(s.display.temp_unit) == TempUnit::C ? TempUnit::F : TempUnit::C;
      unitOverride_.reset();
      touchSettings();
      break;
    case Action::SettingsNextPage:
      model_.settingsPage = (model_.settingsPage + 1) % (ui::kPowerPage + 1);
      break;
    case Action::GoOverview:
      if (settingsDirty_) flushSettings();
      goOverview();
      break;
    case Action::GoSettings:
      model_.confirmRemove = false;
      openMenu();
      break;
    case Action::PollNow:
      pollRequested_ = true;
      break;
    case Action::CloseSetup:
      closeSetup();
      break;
  }
  dirty_ = true;
}

void App::closeSetup() {
  if (demoSetup_ != websetup::Mode::Off) demoSetup_ = websetup::Mode::Off;
  else portal_.stop();
  dirty_ = true;
}

void App::goOverview() {
  model_.screen = ui::Screen::View;
  model_.view = 0;
  model_.cellsPage = false;
  model_.confirmRemove = false;
  dirty_ = true;
}

void App::back() {
  if (settingsDirty_) flushSettings();
  model_.confirmRemove = false;
  switch (model_.screen) {
    case ui::Screen::Alerts:
    case ui::Screen::Pair: model_.screen = ui::Screen::Settings; break;
    case ui::Screen::Settings:
      if (model_.settingsPage > 0) model_.settingsPage = 0;
      else model_.screen = ui::Screen::View;
      break;
    case ui::Screen::View: model_.cellsPage = false; break;
  }
  dirty_ = true;
}

void App::stepView(int dir) {
  const int n = static_cast<int>(model_.batteries.size());
  model_.view = dir > 0 ? view::nextView(model_.view, n) : view::prevView(model_.view, n);
  model_.cellsPage = false;
  model_.confirmRemove = false;
  dirty_ = true;
}

void App::openMenu() {
  model_.screen = ui::Screen::Settings;
  model_.settingsPage = 0;
  dirty_ = true;
}

void App::closeMenu() {
  if (settingsDirty_) flushSettings();
  model_.screen = ui::Screen::View;
  model_.confirmRemove = false;
  dirty_ = true;
}

// Order matches Ui::drawAlerts: SOC low, cell low, cell high, spread, temp high, missed polls.
void App::adjustLimit(int index, int dir) {
  AlertLimits& l = settings_.alerts;
  switch (index) {
    case 0: l.soc_low_pct = std::max(0, std::min(100, l.soc_low_pct + 5 * dir)); break;
    case 1: l.cell_low_v = std::max(2.0f, std::min(l.cell_high_v - 0.05f, l.cell_low_v + 0.05f * dir)); break;
    case 2: l.cell_high_v = std::max(l.cell_low_v + 0.05f, std::min(4.5f, l.cell_high_v + 0.05f * dir)); break;
    case 3: l.cell_spread_mv = std::max(5, std::min(1000, l.cell_spread_mv + 10 * dir)); break;
    case 4: l.temp_high_c = std::max(0, std::min(100, l.temp_high_c + 5 * dir)); break;
    case 5: l.missed_polls = std::max(1, std::min(20, l.missed_polls + dir)); break;
    default: break;
  }
}

void App::render() {
  if (splashHeld()) return;  // keeps the held startup screen, also over a poll's busy text; dirty_ stays set for after
  // The frame is stamped with its start, and takes its blink phase from the same instant: stamped after drawing, a
  // frame that straddled a second would hold the old phase until the next second's change, 2 s in all.
  const uint32_t startMs = millis();
  updateModel(startMs);
  ui_.render(model_);  // draws and pushes
  frameStats_.add(millis() - startMs);
  splashOnScreen_ = false;
  lastRenderMs_ = lastFullRenderMs_ = startMs;
  lastFullShown_ = shown();
  lastFramePulseOnly_ = false;
  dirty_ = false;
}

bool App::renderTick() {
  const uint32_t startMs = millis();
  updateModel(startMs);
  if (!ui_.renderTick(model_)) return false;
  lastRenderMs_ = lastFullRenderMs_ = startMs;
  lastFramePulseOnly_ = false;
  tickFrameStats_.add(millis() - startMs);
  return true;
}

void App::renderPulse() {
  // Only the level moves: the rest of the model, the screen and the touch areas stay as the last full frame left them.
  const uint32_t startMs = millis();
  model_.pulse = pulseAt(startMs);
  if (!ui_.renderPulse(model_)) {
    render();
    return;
  }
  pulseFrameStats_.add(millis() - startMs);
  lastRenderMs_ = startMs;
  lastFramePulseOnly_ = true;
}

view::Shown App::shown() const {
  return {static_cast<int>(model_.screen), model_.view, model_.cellsPage,
          themeShown()};
}

int App::pulseAt(uint32_t ms) const {
  return view::framePulse(pulseOverride_.value_or(-1), animating_, freezePulse_, ms);
}

void App::showSplash(const std::string& status) {
  ui_.showSplash(status);
  splashOnScreen_ = true;
}

void App::endSplashHold() {
  splashHeld_ = false;
  dirty_ = true;
}

bool App::splashHeld() {
  if (splashHeld_ && static_cast<int32_t>(splashHoldUntilMs_ - millis()) <= 0) splashHeld_ = false;  // wrap-safe
  return splashHeld_;
}

bool App::visibleCharging() const {
  auto charging = [](const ui::BatteryView& b) {
    return view::pulseSegment(b.hasReading, b.stale, b.reading.current_a, b.reading.soc_pct, view::kBatterySegments) >= 0;
  };
  const int idx = view::shownBattery(model_.view, static_cast<int>(model_.batteries.size()));
  if (idx < 0) return std::any_of(model_.batteries.begin(), model_.batteries.end(), charging);  // the overview
  return charging(model_.batteries[static_cast<size_t>(idx)]);
}

void App::updateModel(uint32_t nowMs) {
  const int64_t now = time(nullptr);
  model_.settings = &settings_;
  model_.theme = themeShown();
  model_.unit = unitOverride_.value_or(settings_.display.temp_unit);
  model_.batteries.clear();
  model_.demo = demoCount_.has_value();
  if (model_.demo) {
    for (const DemoBattery& d : demoBatteries(*demoCount_)) {
      ui::BatteryView v;
      v.entry = d.entry;
      v.hasReading = d.hasReading;
      v.reading = d.reading;
      v.stale = d.stale;
      v.alerts = d.alerts;
      v.ageS = d.ageS;
      v.rssi = d.rssi;
      model_.batteries.push_back(v);
    }
  } else {
    for (const BatteryEntry& b : settings_.batteries) {
      const BatteryState& st = states_[b.mac];
      ui::BatteryView v;
      v.entry = b;
      v.hasReading = st.hasReading;
      v.reading = st.reading;
      v.stale = st.stale;
      v.alerts = st.alerts;
      v.ageS = st.hasReading && now > st.readingEpoch ? static_cast<uint32_t>(now - st.readingEpoch) : 0;
      v.rssi = st.rssi;
      model_.batteries.push_back(v);
    }
  }
  if (model_.view >= view::viewCount(static_cast<int>(model_.batteries.size()))) {
    model_.view = 0;
    model_.cellsPage = false;
  }
  model_.blinkOn = forceBlinkOn_ || view::blinkOn(nowMs);
  model_.pulse = pulseAt(nowMs);
  ui::StatusView& s = model_.status;
  s.clockValid = timesync::clockValid();
  if (s.clockValid) {
    const std::tm t = timesync::localNow();
    s.clock = ui::fmt("%02d:%02d", t.tm_hour, t.tm_min);
  } else {
    s.clock = "--:--";
  }
  s.wifi = wifi_.connected();
  s.wifiRssi = wifi_.rssi();
  s.mqttEnabled = settings_.mqtt.enabled;
  s.mqttConnected = mqtt_.connected();
  s.deviceBatteryPct = power_.batteryPct();
  s.onUsb = power_.onUsb();
  s.nextPollS = static_cast<int>(std::max<int64_t>(0, nextPollEpoch_ - now));
  s.sdOk = store_.sdMounted() && csvOk_;
  // `demo banner` shows placeholders, never the real secret (also while the real portal is open).
  s.setup = setupView(portal_.mode(), portal_.address(), portal_.secret(), portal_.msLeft(), demoSetup_);
  model_.ip = wifi_.ip();
}

}  // namespace bms
