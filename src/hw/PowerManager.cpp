#include "PowerManager.h"
#include <M5Unified.h>
#include <esp_sleep.h>
#include <algorithm>
#include "hw/Board.h"

namespace bms {

void PowerManager::begin() {
  const uint32_t causes = esp_sleep_get_wakeup_causes();
  // A touch wins over a simultaneous timer wake: the user is at the device.
  if (causes & (1UL << ESP_SLEEP_WAKEUP_EXT0)) wake_ = WakeReason::Touch;
  else if (causes & (1UL << ESP_SLEEP_WAKEUP_TIMER)) wake_ = WakeReason::Timer;
  else wake_ = WakeReason::ColdBoot;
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
    darkWake_ = false;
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
  darkWake_ = false;
}

void PowerManager::startDarkWake() {
  darkWake_ = true;
  M5.Display.setBrightness(0);
  M5.Display.sleep();
  screen_ = Screen::Off;
}

uint32_t PowerManager::idleMs() const { return millis() - lastActivityMs_; }

void PowerManager::update(const DisplaySettings& d) {
  if (darkWake_) return;
  const uint32_t idle = idleMs();
  // Idle time only dims: on battery the device sleeps first, on USB the screen stays on (dim) for good.
  Screen want = Screen::On;
  if (d.dim_after_s > 0 && idle > static_cast<uint32_t>(d.dim_after_s) * 1000UL) want = Screen::Dim;
  const int pct = want == Screen::Dim ? std::max(5, d.brightness_pct / 4) : d.brightness_pct;
  if (want == screen_ && pct == appliedBrightness_) return;
  if (screen_ == Screen::Off) M5.Display.wakeup();  // begin or a dark wake
  M5.Display.setBrightness(static_cast<uint8_t>(pct * 255 / 100));
  appliedBrightness_ = pct;
  screen_ = want;
}

void PowerManager::sleepFor(uint32_t seconds) {
  // AXP192 rails keep their state through ESP32 deep sleep: release the speaker amp and the motor first.
  M5.Speaker.end();
  M5.Power.setVibration(0);
  M5.Power.deepSleep(static_cast<uint64_t>(seconds) * 1000000ULL, true);
}

void PowerManager::shutdown() { M5.Power.powerOff(); }

}  // namespace bms
