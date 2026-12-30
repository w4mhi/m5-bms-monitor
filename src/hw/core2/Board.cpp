#include "hw/Board.h"
#include <M5Unified.h>
#include <SD.h>
#include <SPI.h>
#include <esp_sleep.h>
#include <algorithm>
#include "core/PowerSense.h"

namespace bms::board {

void begin() {
  Serial.begin(115200);  // M5.begin() leaves Serial uninitialised in this setup (verified on device)
  auto cfg = M5.config();
  M5.begin(cfg);
}

bool mountSd() { return SD.begin(GPIO_NUM_4, SPI, 25000000); }

bool readUsb() {
  if (M5.Power.getType() == m5::Power_Class::pmic_axp192) {
    // Core2 v1: USB feeds the AXP192's ACIN. Its VBUS pin sits on the internal 5 V bus, which the board's
    // own boost drives on battery, so VBUS reads ~5 V either way (measured: ACIN 4.9 V/56 mA vs VBUS 5.07 V/0 mA).
    return M5.Power.Axp192.getACINVoltage() > 4.0f;
  }
  // Other PMICs (e.g. Core2 v1.1 AXP2101): VBUS. Not verified on battery for the Core2 v1.1.
  return M5.Power.getVBUSVoltage() > 4000;
}

int readBatteryPct() {
  if (M5.Power.getType() != m5::Power_Class::pmic_axp192) {
    // Other PMICs (e.g. Core2 v1.1 AXP2101): the chip's own fuel-gauge level, one I2C read. M5Unified's AXP2101 read
    // gives 0 on an I2C error, so a failed read shows 0 % (not "--"); anything outside 0..100 is unknown.
    // Not verified on AXP2101.
    const int level = M5.Power.getBatteryLevel();
    return level >= 0 && level <= 100 ? level : -1;
  }
  // The AXP192 read zero-fills on an I2C error: a battery below 2.5 V is a failed read, not an empty cell.
  // The level comes from the same reading, linear from 3.30 V = 0 % to 4.10 V = 100 % (M5Unified's AXP192 formula).
  const int mv = M5.Power.getBatteryVoltage();
  if (mv < 2500) return -1;
  return cellLevelPct(mv);
}

// Waits for the end of the buzz (40 ms) rather than leave the motor to the loop, which a reading can hold up for seconds.
// Actions follow the release, so a press is not slowed down.
void touchFeedback() {
  M5.Power.setVibration(255);  // the motor needs full level to start in so short a time
  delay(40);
  M5.Power.setVibration(0);
}

WakeReason wakeReason() {
  const uint32_t causes = esp_sleep_get_wakeup_causes();
  // A touch wins over a simultaneous timer wake: the user is at the device.
  if (causes & (1UL << ESP_SLEEP_WAKEUP_EXT0)) return WakeReason::Touch;
  if (causes & (1UL << ESP_SLEEP_WAKEUP_TIMER)) return WakeReason::Timer;
  return WakeReason::ColdBoot;
}

void setBacklight(int brightnessPct, bool dimmed) {
  const int pct = dimmed ? std::max(5, brightnessPct / 4) : brightnessPct;
  M5.Display.setBrightness(static_cast<uint8_t>(pct * 255 / 100));
}

void screenOff() {
  M5.Display.setBrightness(0);
  M5.Display.sleep();
}

void sleepFor(uint32_t seconds, int /*tapMg*/) {
  // AXP192 rails keep their state through ESP32 deep sleep: release the speaker amp and the motor first.
  M5.Speaker.end();
  M5.Power.setVibration(0);
  M5.Power.deepSleep(static_cast<uint64_t>(seconds) * 1000000ULL, true);
}

void printPower() {
  auto& p = M5.Power;
  if (p.getType() == m5::Power_Class::pmic_axp192) {
    Serial.printf("axp192  acin %d %.0f mV %.0f mA  vbus %d %.0f mV %.0f mA\n", p.Axp192.isACIN(),
                  p.Axp192.getACINVoltage() * 1000, p.Axp192.getACINCurrent(), p.Axp192.isVBUS(),
                  p.Axp192.getVBUSVoltage() * 1000, p.Axp192.getVBUSCurrent());
  } else if (p.getType() == m5::Power_Class::pmic_axp2101) {
    Serial.printf("axp2101  vbus %d %.0f mV\n", p.Axp2101.isVBUS(), p.Axp2101.getVBUSVoltage() * 1000);
    if (p.Ina3221[0].isEnabled()) {
      int32_t sh0 = 0, sh1 = 0;
      p.Ina3221[0].getShuntMilliVoltage(0, &sh0);
      p.Ina3221[0].getShuntMilliVoltage(1, &sh1);
      Serial.printf("ina3221  shunt0 %ld  shunt1 %ld\n", static_cast<long>(sh0), static_cast<long>(sh1));
    }
  }
}

}  // namespace bms::board
