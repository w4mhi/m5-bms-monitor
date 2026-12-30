#include "App.h"
#include <M5Unified.h>
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <type_traits>
#include "core/CsvFormat.h"
#include "core/DemoData.h"
#include "core/LowBattery.h"
#include "core/ViewMath.h"
#include "hw/BmsClient.h"
#include "hw/Board.h"
#include "hw/Console.h"
#include "hw/CsvLogger.h"
#include "hw/Notifier.h"
#include "hw/Screenshot.h"
#include "hw/TimeSync.h"
#include "ui/LowBatteryScreen.h"
#include "ui/NeonFonts.h"

namespace bms {
namespace {

// Change this constant whenever the layout of Retained or BatteryState changes (the static_asserts below trip on a size or field-offset change).
constexpr uint32_t kMagic = 0xB35A0002;
constexpr uint32_t kSettingsDebounceMs = 2000;
constexpr uint32_t kReadingShownMs = 5000;  // a wake with a dimmed screen shows the new values this long

struct RetainedBattery {
  char mac[18];
  BatteryState state;
};

struct Retained {
  uint32_t magic;
  int64_t nextPollEpoch;
  int32_t lowReadings;  // consecutive low-battery wakes
  RetainedBattery bats[kMaxBatteries];
};

static_assert(std::is_trivially_copyable<Retained>::value, "Retained is copied as raw bytes");
static_assert(sizeof(BatteryState) == 112, "BatteryState layout changed: bump kMagic, then update these checks");
static_assert(offsetof(BatteryState, stale) == 1 && offsetof(BatteryState, readingEpoch) == 8 &&
                  offsetof(BatteryState, reading) == 16 && offsetof(BatteryState, alerts) == 100 &&
                  offsetof(BatteryState, rssi) == 107,
              "BatteryState field offsets changed: bump kMagic, then update these checks");

// Survives deep sleep. A raw byte buffer, not a Retained object: BatteryState has default member
// initialisers, so a Retained global would get a static constructor that wipes it on every boot.
RTC_NOINIT_ATTR alignas(8) uint8_t g_retainedRaw[sizeof(Retained)];

constexpr uint32_t retainedMagic() { return kMagic ^ static_cast<uint32_t>(sizeof(Retained)); }

std::string makeDeviceId() {
  uint8_t mac[6] = {};
  esp_efuse_mac_get_default(mac);
  char buf[8];
  snprintf(buf, sizeof buf, "%02x%02x%02x", mac[3], mac[4], mac[5]);
  return buf;
}

}  // namespace

void App::setup() {
  board::begin();
  M5.BtnB.setHoldThresh(1000);  // hold MODE 1 s = refresh now
  M5.Speaker.setVolume(160);
  power_.begin();
  const WakeReason wake = power_.wakeReason();
  if (wake == WakeReason::Timer && !power_.onUsb()) power_.startReadingWake();
  ui_.begin();  // allocates the sprite; needs the display only, not the settings
  // Cold boot only (power-on, reset, flashing): the startup screen until setup is done. Timer and touch wakes skip it.
  const bool coldBoot = wake == WakeReason::ColdBoot;
  if (coldBoot) {
    M5.Speaker.begin();  // now, for the beep below: the Tab5's sound chip swallows what is played while it starts
    showSplash("Starting");
    power_.update(Settings{});  // light the screen with the default brightness until the settings are read
    splashShownMs_ = millis();
    showSplash("Reading settings");
  }
  store_.begin();
  settings_ = store_.load();
  if (coldBoot) power_.update(settings_);  // the saved brightness
  if (settings_.on_battery.wake_dim) power_.dimReadingWake();
  if (coldBoot && !settings_.mute) M5.Speaker.tone(2000, 200);  // switched on; waking from sleep stays silent
  timesync::beginFromRtc(settings_.timezone);
  mqtt_.setDeviceId(makeDeviceId());
  if (coldBoot) showSplash("Starting Bluetooth");
  beginBluetooth();
  syncStates();
  registerCommands();

  wake_ = wake;
  waitRelease_ = wake == WakeReason::Touch;
  const int64_t now = time(nullptr);
  int64_t retainedNext = 0;
  // Timer and touch wakes keep the saved schedule; a due poll runs at once either way.
  nextPollEpoch_ = wake != WakeReason::ColdBoot && restoreRetained(retainedNext) ? retainedNext : now;
  if (wake == WakeReason::Timer) {  // an early timer wake still polls instead of costing another awake cycle
    const int64_t margin = std::max<int64_t>(5, settings_.readPeriodS(power_.onUsb()) * 2LL / 100);
    if (nextPollEpoch_ - now <= margin) nextPollEpoch_ = now;
  }
  Serial.printf("BMS Monitor %s, wake %d, %u batteries, device %s\n", FW_VERSION, static_cast<int>(wake),
                static_cast<unsigned>(settings_.batteries.size()), mqtt_.deviceId().c_str());

  if (coldBoot) {
    if (netAllowed()) {
      if (!settings_.wifi.empty()) showSplash("Joining WiFi");
      connectNetwork(20000);
    }
    const bool needPortal = netAllowed() && (settings_.wifi.empty() || !wifi_.connected());
    if (needPortal) {  // poll first so the screen has readings while the portal waits for a phone; its busy screen replaces the splash
      pollAll(false);
      startSetup(websetup::Mode::Hotspot);
    }
    model_.status.busy.clear();
    if (splashOnScreen_) showSplash("Ready");  // not the last step that ran, which a boot without WiFi would hold
    // Keep the startup screen up at least kSplashMinMs, unless something was rendered over it already.
    if (splashOnScreen_) delay(view::splashRemainingMs(splashShownMs_, millis(), view::kSplashMinMs));
  }
  dirty_ = true;
}

void App::loop() {
  M5.update();
  console::loop();
  handleInput();
  portal_.loop();
  if (portalWasActive_ && !portal_.active()) {
    connectNetwork(20000);
    dirty_ = true;
  }
  portalWasActive_ = portal_.active();
  timesync::loop();
  mqtt_.loop();
  power_.update(settings_);
  const bool screenOn = power_.screenOn();
  if (screenOn && !screenWasOn_) {  // back from fully off: start on the overview
    if (settingsDirty_) flushSettings();
    goOverview();
  }
  screenWasOn_ = screenOn;
  // Dimming (or going dark) ends the visit: save pending settings and return to the overview, closing menus and
  // cancelling a half-finished REMOVE. On USB the screen only dims, so this is the idle path back to the overview.
  const bool screenFull = power_.screenFull();
  if (screenOn) ui_.setDimmed(!screenFull);
  if (screenWasFull_ && !screenFull) {
    if (settingsDirty_) flushSettings();
    goOverview();
  }
  screenWasFull_ = screenFull;

  const int64_t now = time(nullptr);
  const int64_t period = settings_.readPeriodS(power_.onUsb());
  if (nextPollEpoch_ - now > period) nextPollEpoch_ = now + period;  // the clock moved back
  // A poll blocks for seconds; keep the portal responsive and run the due poll once it closes.
  const bool demo = demoCount_.has_value();
  if (demo) {  // no polls in demo, but the sleep check still needs a future poll time
    if (pollRequested_ || now >= nextPollEpoch_) nextPollEpoch_ = now + period;
    pollRequested_ = false;
  }
  // Home mode pauses polls while open; the hotspot pauses them while a phone is joined.
  const bool portalBusy = portal_.active() && (portal_.mode() == websetup::Mode::Home || portal_.hasClient());
  if (!demo && !portalBusy && (pollRequested_ || now >= nextPollEpoch_)) {
    pollRequested_ = false;
    pollAll();
  }

  if (settingsDirty_ && millis() - settingsChangedMs_ >= kSettingsDebounceMs) flushSettings();
  checkPower();
  animating_ = view::shouldAnimate(ui_.animates(model_.theme), power_.onUsb(), power_.screenFull(),
                                   model_.screen == ui::Screen::View && !model_.cellsPage && model_.status.setup.mode == websetup::Mode::Off,
                                   visibleCharging(), ui_.canvas() != nullptr);
  // Animating: a frame every kPulseFrameMs. Otherwise once per second, on each change of the second, so the
  // blinking discharge marks show each phase once.
  const uint32_t nowMs = millis();
  const bool due = animating_ ? nowMs - lastRenderMs_ >= kPulseFrameMs : view::secondChanged(lastRenderMs_, nowMs);
  // No frames while a console `splash` is held. Checked on every pass, so an ended hold is cleared long before
  // millis() could move 2^31 ms past its deadline and make it compare as in the future again.
  const bool held = splashHeld();
  if (power_.screenOn() && !held && (dirty_ || due)) {
    // While animating, a frame in the same second as the last full one, with nothing changed since, redraws the
    // pulse cells only.
    const bool pulseOnly = view::pulseOnlyFrame(animating_, dirty_, ui_.hasPulseCells(), lastFullShown_, shown(),
                                                lastFullRenderMs_, nowMs);
    if (pulseOnly) renderPulse();
    else if (dirty_ || !(lastFullShown_ == shown()) || !renderTick()) render();
  }
  delay(10);
}

void App::pollAll(bool allowNet) {
  const int64_t started = time(nullptr);
  int offset = 0;
  const std::tm local = timesync::localNow(&offset);
  const std::string iso = csv::isoTime(local, offset);
  std::string rows;
  bool newAlert = false;
  for (const BatteryEntry& b : settings_.batteries) {
    model_.status.busy = "Reading " + b.name;
    if (power_.screenOn()) {  // the poll blocks for seconds: show the mark steady (▼ visible) meanwhile
      forceBlinkOn_ = true;
      render();
      forceBlinkOn_ = false;
    }
    PollResult res = pollBattery(b);
    if (res.error != PollError::None) {
      delay(500);
      res = pollBattery(b);  // one retry
    }
    BatteryState& st = states_[b.mac];
    const bool ok = res.error == PollError::None;
    if (!ok) st.rssi = 0;
    else if (res.rssi != 0) st.rssi = res.rssi;
    if (ok) {
      st.reading = res.reading;
      st.hasReading = true;
      st.readingEpoch = time(nullptr);
    }
    st.stale = !ok;
    if (!evaluateAlerts(st.alerts, settings_.alerts, ok ? &res.reading : nullptr).empty()) newAlert = true;
    rows += csv::row(iso, b.name, b.mac, pollErrorCode(res.error), ok ? &res.reading : nullptr);
    Serial.printf("%s %s: %s\n", iso.c_str(), b.name.c_str(), pollErrorCode(res.error));
  }
  model_.status.busy.clear();
  nextPollEpoch_ = started + settings_.readPeriodS(power_.onUsb());
  pollDoneMs_ = millis();
  if (!rows.empty()) csvOk_ = store_.ensureSd(!csvOk_) && appendCsv(local, timesync::clockValid(), rows);
  if (newAlert) {
    power_.noteActivity();
    notifyAlert(settings_.mute);
  }
  // Reconnect policy lives here: no auto-reconnect in WifiManager. Bounded by the connect timeout.
  // One attempt per poll: connectNetwork joins WiFi if needed and (re)connects MQTT.
  if (allowNet && netAllowed() && (!wifi_.connected() || (settings_.mqtt.enabled && !mqtt_.connected()))) connectNetwork(10000);
  publishAll(iso);
  dirty_ = true;
}

void App::publishAll(const std::string& iso) {
  if (!settings_.mqtt.enabled) return;
  if (!power_.onUsb() && !settings_.mqtt.on_battery) return;
  if (!mqtt_.connected()) return;
  const int expire = settings_.expireS();
  for (const BatteryEntry& b : settings_.batteries) {
    const BatteryState& st = states_[b.mac];
    if (st.hasReading && !st.stale) mqtt_.publishBattery(b, st.reading, iso, expire);
  }
}

// WiFi and MQTT draw power: on battery only when MQTT on battery is allowed.
bool App::netAllowed() const { return power_.onUsb() || (settings_.mqtt.enabled && settings_.mqtt.on_battery); }

void App::connectNetwork(uint32_t timeoutMs) {
  if (portal_.active() || settings_.wifi.empty() || !netAllowed()) return;
  if (!wifi_.connected()) wifi_.connect(settings_.wifi, timeoutMs);
  if (!wifi_.connected()) return;
  if (!ntpStarted_) {
    timesync::startNtp(settings_.timezone);
    ntpStarted_ = true;
  }
  if (settings_.mqtt.enabled) mqtt_.connect(settings_.mqtt);
}

void App::checkPower() {
  // The low-battery rule sees the simulated "on battery at <pct> %" while `power sim` is set; nothing else does.
  const bool realUsb = power_.onUsb();
  const bool simulated = lowBatSim_.has_value();
  const bool powerOff = lowBat_.step(!simulated && realUsb, simulated ? *lowBatSim_ : power_.batteryPct(), millis());
  if (powerOff) {
    M5.Display.wakeup();
    board::setBacklight(80, false);
    ui::showLowBattery(M5.Display, 7000);
    if (settingsDirty_) flushSettings();
    power_.shutdown();
  }
  if (realUsb) return;  // stays awake on real USB, whatever the simulation says
  if (portal_.active()) return;
  if (power_.readingWake()) {  // sleeps again as soon as its poll is done, or has been shown
    if (power_.screenOn() && millis() - pollDoneMs_ < kReadingShownMs) return;
  } else if (power_.idleMs() < settings_.on_battery.sleep_after_s * 1000UL) {
    return;
  }
  const int64_t secs = nextPollEpoch_ - static_cast<int64_t>(time(nullptr));
  if (secs < 5) return;  // a poll is due; stay awake for it
  enterSleep(secs);
}

void App::enterSleep(int64_t secs) {
  if (settingsDirty_) flushSettings();
  saveRetained();
  // 300 ms for the last MQTT publish to leave. The RTC is written only if an NTP sync has already completed: SNTP's
  // first request can take up to 5 s, so a sync started this wake rarely finishes here.
  if (wifi_.connected()) {
    for (const uint32_t start = millis(); millis() - start < 300;) {
      mqtt_.loop();
      timesync::loop();
      delay(10);
    }
  }
  mqtt_.disconnect();
  wifi_.off();
  Serial.printf("sleeping %lld s\n", static_cast<long long>(secs));
  Serial.flush();
  power_.sleepFor(static_cast<uint32_t>(secs), settings_.on_battery.tap_mg);
}

void App::startSetup(websetup::Mode mode) {
  const auto onSave = [this] {
    mqtt_.disconnect();  // connectNetwork reconnects with the saved settings when the portal closes
    saveSettings();
  };
  if (mode == websetup::Mode::Home && !portal_.startHome(&settings_, onSave)) mode = websetup::Mode::Hotspot;
  if (mode == websetup::Mode::Hotspot) portal_.startHotspot(&settings_, onSave);
  dirty_ = true;
}

void App::touchSettings() {
  settingsDirty_ = true;
  settingsChangedMs_ = millis();
}

void App::flushSettings() {
  settingsDirty_ = false;
  saveSettings();
}

void App::saveSettings() {
  settingsDirty_ = false;
  if (!store_.save(settings_)) Serial.println("config: SD write failed; kept in flash");
  dirty_ = true;
}

void App::syncStates() {
  for (auto it = states_.begin(); it != states_.end();) {
    if (settings_.findBattery(it->first) < 0) it = states_.erase(it);
    else ++it;
  }
  for (const BatteryEntry& b : settings_.batteries) states_[b.mac];  // creates missing entries
}

void App::saveRetained() {
  Retained r{};
  r.magic = retainedMagic();
  r.nextPollEpoch = nextPollEpoch_;
  r.lowReadings = lowBatSim_ ? 0 : lowBat_.count();  // a simulated count never carries into a real wake
  for (int i = 0; i < kMaxBatteries && i < static_cast<int>(settings_.batteries.size()); i++) {
    const BatteryEntry& b = settings_.batteries[i];
    std::strncpy(r.bats[i].mac, b.mac.c_str(), sizeof r.bats[i].mac - 1);
    r.bats[i].state = states_[b.mac];
  }
  std::memcpy(g_retainedRaw, &r, sizeof r);
}

bool App::restoreRetained(int64_t& nextPoll) {
  Retained r;
  std::memcpy(&r, g_retainedRaw, sizeof r);
  if (r.magic != retainedMagic()) return false;
  for (const BatteryEntry& b : settings_.batteries)
    for (const RetainedBattery& rb : r.bats) {
      const size_t n = strnlen(rb.mac, sizeof rb.mac);  // bounded: never reads past the array
      if (n > 0 && b.mac.size() == n && std::memcmp(b.mac.data(), rb.mac, n) == 0) states_[b.mac] = rb.state;
    }
  nextPoll = r.nextPollEpoch;
  lowBat_.setCount(r.lowReadings);
  return true;
}

void App::registerCommands() {
  console::add("fonts", "fonts       - check the embedded Neon fonts", [](const console::Args&) {
    const struct { const char* name; const lgfx::IFont* f; } all[] = {
        {"title", ui::neon::titleFont()}, {"tag", ui::neon::tagFont()},   {"value", ui::neon::valueFont()},
        {"small", ui::neon::smallFont()}, {"soc", ui::neon::socFont()},   {"socBig", ui::neon::socBigFont()}};
    for (const auto& e : all) {
      if (e.f == &fonts::AsciiFont8x16) {  // did not load (NeonFonts.cpp): not a VLWfont
        Serial.printf("font %s fallback\n", e.name);
        continue;
      }
      const auto* v = static_cast<const lgfx::VLWfont*>(e.f);
      Serial.printf("font %s glyphs %u yAdvance %u\n", e.name, v->gCount, v->yAdvance);
    }
  });
  console::add("demo",
               "demo <0-4|off> | theme <hud|neon|meter|nixie|matrix|off> | unit <C|F|off> | banner <on|home|off> | pulse <0-255|off>"
               " - for screenshots, not saved",
               [this](const console::Args& a) {
    endSplashHold();
    using Kind = DemoCommand::Kind;
    const DemoCommand c = parseDemoCommand(a);
    switch (c.kind) {
      case Kind::Usage:
        Serial.println("usage: demo <0-4|off> | demo theme <hud|neon|meter|nixie|matrix|off> | demo unit <C|F|off> | "
                       "demo banner <on|home|off> | demo pulse <0-255|off>");
        return;
      case Kind::Batteries:
        demoCount_ = c.count;
        pulseOverride_.reset();  // each demo screen starts without a held pulse (tools/demo_sheet.py: pulse2 sets one)
        goOverview();
        Serial.printf("demo %d\n", c.count);
        return;
      case Kind::Off:  // the real batteries; the demo theme and unit stay until their own `off`
        if (demoCount_.has_value()) pollRequested_ = true;  // polls were held off
        demoCount_.reset();
        demoSetup_ = websetup::Mode::Off;
        pulseOverride_.reset();
        goOverview();
        Serial.println("demo off");
        return;
      case Kind::Theme:
        if (c.off) themeOverride_.reset();
        else themeOverride_ = c.theme;
        Serial.printf("demo theme %s\n", c.off ? "off" : themeName(c.theme));
        break;
      case Kind::Unit:
        if (c.off) unitOverride_.reset();
        else unitOverride_ = c.unit;
        Serial.printf("demo unit %s\n", c.off ? "off" : tempUnitName(c.unit));
        break;
      case Kind::Banner:  // the screen only: the portal does not start and WiFi is left alone
        demoSetup_ = c.banner;
        Serial.printf("demo banner %s\n", c.off ? "off" : c.banner == websetup::Mode::Home ? "home" : "on");
        break;
      case Kind::Pulse:
        if (c.off) pulseOverride_.reset();
        else pulseOverride_ = c.pulse;
        if (c.off) Serial.println("demo pulse off");
        else Serial.printf("demo pulse %d\n", c.pulse);
        break;
    }
    dirty_ = true;
  });
  console::add("ui", "ui view <n> [cells] | settings <0-2> | alerts | pair | unit <C|F> | theme <hud|neon|meter|nixie|matrix>",
               [this](const console::Args& a) {
    endSplashHold();
    const std::string w = a.size() > 1 ? a[1] : "";
    const std::string v = a.size() > 2 ? a[2] : "";
    if (w == "view") {
      model_.screen = ui::Screen::View;
      model_.view = std::max(0, atoi(v.c_str()));
      model_.cellsPage = a.size() > 3 && a[3] == "cells";
      model_.confirmRemove = false;
    } else if (w == "settings") {
      model_.screen = ui::Screen::Settings;
      model_.settingsPage = std::max(0, std::min(ui::kPowerPage, atoi(v.c_str())));
    } else if (w == "alerts") {
      model_.screen = ui::Screen::Alerts;
    } else if (w == "pair") {
      model_.screen = ui::Screen::Pair;
    } else if (w == "unit") {
      const TempUnit want = (v == "F" || v == "f") ? TempUnit::F : TempUnit::C;
      unitOverride_.reset();
      if (settings_.display.temp_unit != want) handleAction(ui::Action::ToggleTempUnit, 0);
    } else if (w == "theme") {
      ThemeId want = ThemeId::Hud;
      for (ThemeId id : {ThemeId::Neon, ThemeId::Meter, ThemeId::Nixie, ThemeId::Matrix})
        if (v == themeName(id)) want = id;
      themeOverride_.reset();
      for (int i = 0; i < 6 && settings_.display.theme != want; i++) handleAction(ui::Action::NextTheme, 0);
    } else {
      Serial.println("usage: ui view <n> [cells] | settings <0-2> | alerts | pair | unit <C|F> | theme <hud|neon|meter|nixie|matrix>");
      return;
    }
    dirty_ = true;
    Serial.printf("ui %s %s\n", w.c_str(), v.c_str());
  });
  console::add("status", "status      - settings and last readings", [this](const console::Args&) {
    Serial.printf("wake %d  fw %s  sd %s  wifi %s  mqtt %s  usb %d  battery %d%%  mute %d  next poll in %lld s\n", static_cast<int>(wake_), FW_VERSION,
                  store_.sdMounted() ? "ok" : "missing", wifi_.connected() ? wifi_.ip().c_str() : "off",
                  mqtt_.connected() ? "connected" : "off", power_.onUsb(), power_.batteryPct(), settings_.mute,
                  static_cast<long long>(nextPollEpoch_ - static_cast<int64_t>(time(nullptr))));
    Serial.printf("  heap free %u  min free %u  largest internal block %u\n", static_cast<unsigned>(ESP.getFreeHeap()),
                  static_cast<unsigned>(ESP.getMinFreeHeap()),
                  static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
    Serial.printf("  frame last/max %u/%u ms, tick last/max %u/%u ms, pulse last/max %u/%u ms\n", static_cast<unsigned>(frameStats_.last()),
                  static_cast<unsigned>(frameStats_.max()), static_cast<unsigned>(tickFrameStats_.last()),
                  static_cast<unsigned>(tickFrameStats_.max()), static_cast<unsigned>(pulseFrameStats_.last()),
                  static_cast<unsigned>(pulseFrameStats_.max()));
    for (const BatteryEntry& b : settings_.batteries) {
      const BatteryState& st = states_[b.mac];
      std::string active;
      for (size_t k = 0; k < kAlertKinds; k++)
        if (st.alerts.active[k]) active += std::string(active.empty() ? "" : ",") + alertLabel(static_cast<AlertKind>(k));
      const long long age = st.hasReading ? static_cast<long long>(time(nullptr) - st.readingEpoch) : -1;
      Serial.printf("  %s %s %s soc %u%% %.2f V %.2f A age %lld s missed %u alerts %s\n", b.name.c_str(),
                    b.mac.c_str(), st.stale ? "STALE" : "ok", st.reading.soc_pct, st.reading.voltage_v,
                    st.reading.current_a, age, static_cast<unsigned>(st.alerts.missed),
                    active.empty() ? "none" : active.c_str());
    }
  });
  console::add("tap", "tap <x> <y> - tap the screen (debug)", [this](const console::Args& a) {
    if (a.size() != 3) {
      Serial.println("usage: tap <x> <y>");
      return;
    }
    const ui::Hit hit = ui_.hitAt(atoi(a[1].c_str()), atoi(a[2].c_str()));
    Serial.printf("tap: action %d arg %d\n", static_cast<int>(hit.action), hit.arg);
    handleAction(hit.action, hit.arg);
  });
  console::add("touch", "touch       - the touch feedback: a buzz or a click", [](const console::Args&) { board::touchFeedback(); });
  console::add("poll", "poll        - read all batteries now", [this](const console::Args&) { pollRequested_ = true; });
  console::add("splash", "splash [text] - show the startup screen for 15 s (screenshots)", [this](const console::Args& a) {
    std::string text;
    for (size_t i = 1; i < a.size(); i++) text += (i > 1 ? " " : "") + a[i];
    if (text.empty()) text = "Starting";
    showSplash(text);
    splashHeld_ = true;
    splashHoldUntilMs_ = millis() + kSplashHoldMs;
    power_.noteActivity();  // light a dimmed or dark screen so the held frame shows
    Serial.printf("splash %s\n", text.c_str());
  });
  console::add("shot", "shot [raw]  - dump the screen (tools/screenshot.py); raw: as last drawn",
               [this](const console::Args& a) {
    if (portal_.active()) {  // the screen shows the real code or hotspot password: never sent over serial
      Serial.println("shot: refused while the setup page is open (use demo banner)");
      return;
    }
    if (a.size() > 1 && a[1] == "raw") {  // the sprite as the last frame left it, full or pulse-only: no new frame
      Serial.printf("shot raw: last frame %s, pulse %d\n", lastFramePulseOnly_ ? "pulse-only" : "full", model_.pulse);
    } else {
      // The same frame at any moment: the blink on, the Neon pulse at its resting level (or a `demo pulse` level).
      forceBlinkOn_ = true;
      freezePulse_ = true;
      render();  // draws nothing while a startup screen is held, so the held frame is dumped as drawn
      forceBlinkOn_ = false;
      freezePulse_ = false;
      dirty_ = true;  // the next frame is a full one, never pulse-only frames over the forced blink
    }
    if (ui_.canvas()) dumpScreenshot(*ui_.canvas());
    else Serial.println("shot: no sprite (drawing direct)");
  });
  console::add("portal", "portal [off] - start the setup hotspot, or close the setup page", [this](const console::Args& a) {
    if (a.size() > 1 && a[1] == "off") closeSetup();
    else startSetup(websetup::Mode::Hotspot);
  });
  console::add("web", "web         - open the setup page on the home WiFi", [this](const console::Args&) {
    if (!wifi_.connected()) {
      Serial.println("web: not on WiFi");
      return;
    }
    startSetup(websetup::Mode::Home);
  });
  console::add("buzz", "buzz        - test the alert", [](const console::Args&) { notifyAlert(false); });
  console::add("power", "power       - raw power readings; power sim <0-100|off> fakes the low-battery input, power screen shows its warning and restarts (debug)", [this](const console::Args& a) {
    if (a.size() > 1 && a[1] == "screen") {
      if (settingsDirty_) flushSettings();
      board::setBacklight(80, false);
      ui::showLowBattery(M5.Display, 7000);
      ESP.restart();
    }
    if (a.size() > 1 && a[1] == "sim") {
      if (a.size() == 3 && a[2] == "off") {
        lowBatSim_.reset();
        lowBat_.reset();
        lowBat_.step(power_.onUsb(), power_.batteryPct(), millis());  // the count the real inputs give
        Serial.println("power sim: off");
      } else {
        char* end = nullptr;
        const long v = a.size() == 3 ? strtol(a[2].c_str(), &end, 10) : -1;
        if (a.size() != 3 || a[2].empty() || *end != '\0' || v < 0 || v > 100) {
          Serial.println("usage: power sim <0-100|off>");
        } else {
          lowBatSim_ = static_cast<int>(v);
          lowBat_.reset();
          Serial.printf("power sim: low-battery rule sees battery at %ld %%; everything else keeps the real values\n", v);
        }
      }
      return;
    }
    auto& p = M5.Power;
    Serial.printf("pmic %d  onUsb %d  vbus %d mV  ext_out %d  batt %d mV %d mA  charging %d  level %d%%\n",
                  static_cast<int>(p.getType()), power_.onUsb(), p.getVBUSVoltage(), p.getExtOutput(),
                  p.getBatteryVoltage(), static_cast<int>(p.getBatteryCurrent()), p.isCharging(), static_cast<int>(p.getBatteryLevel()));
    board::printPower();
  });
  console::add("log", "log [file]  - list the log files on the SD card, or print one", [this](const console::Args& a) {
    if (!store_.sdMounted()) Serial.println("log: no SD card");
    else if (a.size() > 1) printLog(a[1]);
    else listLogs();
  });
  console::add("sleep", "sleep <s>   - deep sleep as on battery (debug)", [this](const console::Args& a) {
    const int64_t secs = a.size() > 1 ? atoll(a[1].c_str()) : 0;
    if (secs < 1 || secs > 86400) Serial.println("usage: sleep <1..86400 seconds>");
    else enterSleep(secs);
  });
  console::add("reboot", "reboot      - restart", [this](const console::Args&) {
    if (settingsDirty_) flushSettings();
    ESP.restart();
  });
}

}  // namespace bms
