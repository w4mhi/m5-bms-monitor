#include "PowerSense.h"
#include <algorithm>

namespace bms {

int cellLevelPct(int cellMv) { return std::max(0, std::min(100, (cellMv - 3300) * 100 / 800)); }

uint32_t dimDelayS(int dimAfterS, bool onUsb) {
  if (dimAfterS <= 0) return 0;
  const uint32_t s = static_cast<uint32_t>(dimAfterS);
  return onUsb ? s : std::min(s, kBatteryDimS);
}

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
