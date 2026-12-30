#pragma once
#include <cstdint>
#include "core/Settings.h"
#include "hw/Board.h"

namespace bms {

class PowerManager {
 public:
  void begin();  // reads the wake cause
  WakeReason wakeReason() const { return wake_; }
  bool onUsb() const;       // USB power present (read at most once a second)
  int batteryPct() const;   // device battery, -1 when unknown or the read looks failed (read at most once a second)
  void noteActivity();      // a touch or button: restart the idle timer, and light a dark wake
  void startReadingWake();  // timer wake: screen off (or dimmed, see dimReadingWake) until noteActivity()
  void dimReadingWake() { dimWake_ = readingWake_; }  // show the screen dimmed during this timer wake
  bool readingWake() const { return readingWake_; }
  void update(const Settings& s);  // dims or wakes the screen
  bool screenOn() const { return screen_ != Screen::Off; }
  bool screenFull() const { return screen_ == Screen::On; }  // on and not dimmed
  uint32_t idleMs() const;
  void sleepFor(uint32_t seconds, int tapMg);  // deep sleep; wakes on the timer or a touch
  void shutdown();

 private:
  enum class Screen { On, Dim, Off };
  Screen screen_ = Screen::On;
  int appliedBrightness_ = -1;
  WakeReason wake_ = WakeReason::ColdBoot;
  mutable uint32_t lastActivityMs_ = 0;  // onUsb() counts a power-source change as activity
  mutable bool usb_ = true;
  mutable uint32_t usbReadMs_ = 0;
  mutable bool usbRead_ = false;
  bool dimWake_ = false;  // counts only while readingWake_
  mutable bool readingWake_ = false;  // onUsb() clears it on a power-source change
  mutable int pct_ = -1;
  mutable uint32_t pctReadMs_ = 0;
  mutable bool pctRead_ = false;
};

}  // namespace bms
