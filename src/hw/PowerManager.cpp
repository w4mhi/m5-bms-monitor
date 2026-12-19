#include "PowerManager.h"
#include <M5Unified.h>
#include <esp_sleep.h>
#include <algorithm>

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
  bool usb;
  if (M5.Power.getType() == m5::Power_Class::pmic_axp192) {
    // Core2 v1: USB feeds the AXP192's ACIN. Its VBUS pin sits on the internal 5 V bus, which the board's
    // own boost drives on battery, so VBUS reads ~5 V either way (measured: ACIN 4.9 V/56 mA vs VBUS 5.07 V/0 mA).
    usb = M5.Power.Axp192.getACINVoltage() > 4.0f;
  } else {
    // Other PMICs (e.g. Core2 v1.1 AXP2101): VBUS. Not verified on battery for the Core2 v1.1.
    usb = M5.Power.getVBUSVoltage() > 4000;
  }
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
  if (M5.Power.getType() != m5::Power_Class::pmic_axp192) {
    // Other PMICs (e.g. Core2 v1.1 AXP2101): the chip's own fuel-gauge level, one I2C read. M5Unified's AXP2101 read
    // gives 0 on an I2C error, so a failed read shows 0 % (not "--"); anything outside 0..100 is unknown.
    // Not verified on AXP2101.
    const int level = M5.Power.getBatteryLevel();
    pct_ = level >= 0 && level <= 100 ? level : -1;
    return pct_;
  }
  // The AXP192 read zero-fills on an I2C error: a battery below 2.5 V is a failed read, not an empty cell.
  // The level comes from the same reading, linear from 3.30 V = 0 % to 4.10 V = 100 % (M5Unified's AXP192 formula).
  const int mv = M5.Power.getBatteryVoltage();
  if (mv < 2500) pct_ = -1;
  else pct_ = std::max(0, std::min(100, (mv - 3300) * 100 / 800));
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
