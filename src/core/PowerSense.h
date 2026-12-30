#pragma once
#include <cstdint>

namespace bms {

// Charge level of a Li-ion cell from its voltage: linear from 3.30 V = 0 % to 4.10 V = 100 %.
int cellLevelPct(int cellMv);

// On the internal battery an untouched screen dims, then the device sleeps.
constexpr uint32_t kBatteryDimS = 30;
constexpr uint32_t kBatterySleepS = 60;

// Seconds without a touch until the screen dims, 0 = never. `dimAfterS` is the setting: on battery it can only shorten.
uint32_t dimDelayS(int dimAfterS, bool onUsb);

// Tells USB from battery power on a board that cannot measure the USB voltage, from the battery's current: on USB the
// battery charges or rests, without it the battery feeds the board.
class UsbSense {
 public:
  static constexpr int kDrainMa = 50;            // the board itself draws well over this while it is awake
  static constexpr int kReadingsToBattery = 3;   // a short load peak on USB must not look like unplugging

  // Feed one reading (positive mA = charging); true = on USB. `hostSeen`: a computer is talking on the USB port.
  // The first reading decides at once; later, plugging in counts at once and unplugging after kReadingsToBattery.
  bool step(int batteryMa, bool hostSeen);
  bool onUsb() const { return usb_; }  // the last answer, for when a reading fails

 private:
  bool usb_ = true;
  bool started_ = false;
  int drains_ = 0;
};

}  // namespace bms
