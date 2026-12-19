#include "LowBattery.h"

namespace bms {

bool LowBattery::step(bool onUsb, int pct, uint32_t nowMs) {
  if (onUsb) {
    count_ = 0;
    return false;
  }
  if (pct >= kLowPct) count_ = 0;
  else if (pct >= 0 && (!countedThisBoot_ || nowMs - lastMs_ >= kReadingGapMs)) {
    count_++;
    countedThisBoot_ = true;
    lastMs_ = nowMs;
  }
  return count_ >= kReadingsToPowerOff;
}

void LowBattery::setCount(int n) { count_ = n < 0 ? 0 : (n > kReadingsToPowerOff ? kReadingsToPowerOff : n); }

void LowBattery::reset() {
  count_ = 0;
  countedThisBoot_ = false;
}

}  // namespace bms
