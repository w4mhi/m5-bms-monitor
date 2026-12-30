#include "PowerSense.h"
#include <algorithm>

namespace bms {

int cellLevelPct(int cellMv) { return std::max(0, std::min(100, (cellMv - 3300) * 100 / 800)); }

bool UsbSense::step(int batteryMa, bool hostSeen) {
  if (hostSeen || batteryMa > -kDrainMa) {
    usb_ = true;
    drains_ = 0;
  } else if (!started_ || ++drains_ >= kReadingsToBattery) {
    usb_ = false;
  }
  started_ = true;
  return usb_;
}

}  // namespace bms
