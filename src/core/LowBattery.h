#pragma once
#include <cstdint>

namespace bms {

// The low-battery shutdown rule, free of hardware: on battery, a reading below kLowPct counts. The first low reading
// of a boot counts at once (wakes are far enough apart); later ones only kReadingGapMs apart. USB or a reading of
// kLowPct or more resets the count; a failed read (negative) is ignored. kReadingsToPowerOff counts mean power off.
class LowBattery {
 public:
  static constexpr int kLowPct = 10;
  static constexpr int kReadingsToPowerOff = 3;
  static constexpr uint32_t kReadingGapMs = 10000;

  // Feed one reading; true when the device must power off now.
  bool step(bool onUsb, int pct, uint32_t nowMs);
  int count() const { return count_; }
  void setCount(int n);  // the count carried in from a previous wake, clamped to 0..kReadingsToPowerOff
  void reset();          // count 0, and the next low reading counts at once

 private:
  int count_ = 0;
  uint32_t lastMs_ = 0;
  bool countedThisBoot_ = false;
};

}  // namespace bms
