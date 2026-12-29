#pragma once

// What differs between the devices, one implementation each: hw/core2/Board.cpp and hw/tab5/Board.cpp.
namespace bms::board {

void begin();            // serial port, M5Unified, display orientation
bool mountSd();          // SD.begin with the board's pins
bool readUsb();          // USB power present
int readBatteryPct();    // the device's own battery, -1 = unknown
void printPower();       // raw power readings for the `power` command

}  // namespace bms::board
