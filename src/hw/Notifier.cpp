#include "Notifier.h"
#include <M5Unified.h>

namespace bms {

namespace {
// Full motor level: M5Unified clamps it to the vibration rail's maximum (AXP192 LDO3 3.3 V, AXP2101 DLDO1).
// At the earlier level (~2.9 V) and ~0.4 s the motor was too weak to feel on a desk.
constexpr uint8_t kVibrationLevel = 255;
constexpr uint32_t kVibrationMs = 700;
}  // namespace

void notifyAlert(bool mute) {
  if (mute) return;
  const uint32_t start = millis();
  if (!M5.Power.setVibration(kVibrationLevel)) Serial.println("alert: vibration motor not available");
  M5.Speaker.tone(2200, 120);
  delay(180);
  M5.Speaker.tone(2200, 120);
  const uint32_t elapsed = millis() - start;
  if (elapsed < kVibrationMs) delay(kVibrationMs - elapsed);
  M5.Power.setVibration(0);
}

}  // namespace bms
