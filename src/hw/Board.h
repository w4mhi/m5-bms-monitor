#pragma once
#include <cstdint>

// What differs between the devices, one implementation each: hw/core2/Board.cpp and hw/tab5/Board.cpp.
namespace bms {
enum class WakeReason { ColdBoot, Timer, Touch };
}

namespace bms::board {

void begin();            // serial port, M5Unified, display orientation
bool mountSd();          // SD.begin with the board's pins
bool readUsb();          // USB power present
int readBatteryPct();    // the device's own battery, -1 = unknown
void touchFeedback();    // confirms a press: a short buzz (Core2) or click (Tab5, which has no motor)
WakeReason wakeReason();           // why this boot happened
// Low-power sleep; the timer or a tap ends it with a restart. tapMg: the jolt that counts as a tap (Tab5 only).
void sleepFor(uint32_t seconds, int tapMg);
void setBacklight(int brightnessPct, bool dimmed);  // for the brightness setting, 1-100
void screenOff();                  // for a reading in the dark: a touch must still be noticed
void printPower();       // raw power readings for the `power` command

}  // namespace bms::board
