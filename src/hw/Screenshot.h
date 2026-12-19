#pragma once
#include <M5GFX.h>
namespace bms {
// Prints "SHOT BEGIN w h", one line of RGB565 hex per row, then "SHOT END" (tools/screenshot.py).
void dumpScreenshot(M5Canvas& canvas);
}
