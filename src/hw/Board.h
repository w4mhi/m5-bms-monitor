#pragma once
#include "core/ScreenMap.h"

// What differs between the devices, one implementation each: hw/core2/Board.cpp and hw/tab5/Board.cpp.
namespace bms::board {

void begin();            // serial port, M5Unified, display orientation
ScreenMap screenMap();   // where the 320x240 picture goes on the panel
// The buttons A, B, C are areas of the touch screen that Ui must draw: a strip left of the picture, A on top.
bool drawsButtons();
bool mountSd();          // SD.begin with the board's pins
bool readUsb();          // USB power present
int readBatteryPct();    // the device's own battery, -1 = unknown
void printPower();       // raw power readings for the `power` command

}  // namespace bms::board
