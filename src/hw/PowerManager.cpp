#include "PowerManager.h"
#include <M5Unified.h>

namespace bms {

void PowerManager::begin() {
  wake_ = board::wakeReason();
  lastActivityMs_ = millis();
}

bool PowerManager::onUsb() const {
  const uint32_t now = millis();
  if (usbRead_ && now - usbReadMs_ < 1000) return usb_;
  const bool first = !usbRead_;
  usbRead_ = true;
  usbReadMs_ = now;
  const bool usb = board::readUsb();
  // Plugging in or unplugging counts as activity: the screen wakes and the idle-sleep countdown restarts,
  // so unplugging never puts the device straight to sleep.
  if (!first && usb != usb_) {
    lastActivityMs_ = now;
    readingWake_ = false;
  }
  usb_ = usb;
  return usb_;
}

int PowerManager::batteryPct() const {
  const uint32_t now = millis();
  if (pctRead_ && now - pctReadMs_ < 1000) return pct_;
  pctRead_ = true;
  pctReadMs_ = now;
  pct_ = board::readBatteryPct();
  return pct_;
}

void PowerManager::noteActivity() {
  lastActivityMs_ = millis();
  readingWake_ = false;
}

void PowerManager::startReadingWake() {
  readingWake_ = true;
  board::screenOff();
  screen_ = Screen::Off;
}

uint32_t PowerManager::idleMs() const { return millis() - lastActivityMs_; }

void PowerManager::update(const Settings& s) {
  if (readingWake_ && !dimWake_) return;
  const DisplaySettings& d = s.display;
  // Idle time only dims here. On battery App::checkPower() then puts the device to sleep; on USB it stays dim for good.
  Screen want = Screen::On;
  const uint32_t dimS = onUsb() ? d.dim_after_s : s.on_battery.dim_after_s;
  if (readingWake_ || (dimS > 0 && idleMs() > dimS * 1000UL)) want = Screen::Dim;
  if (want == screen_ && d.brightness_pct == appliedBrightness_) return;
  if (screen_ == Screen::Off) M5.Display.wakeup();  // begin or a dark wake
  board::setBacklight(d.brightness_pct, want == Screen::Dim);
  appliedBrightness_ = d.brightness_pct;
  screen_ = want;
}

void PowerManager::sleepFor(uint32_t seconds, int tapMg) { board::sleepFor(seconds, tapMg); }

void PowerManager::shutdown() { M5.Power.powerOff(); }

}  // namespace bms
