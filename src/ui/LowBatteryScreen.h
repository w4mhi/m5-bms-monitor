#pragma once
#include <M5GFX.h>

namespace bms::ui {

// The last screen before a low-battery power-off: a battery that drains, with a "!", and what to do. Draws straight
// to the display and returns after about `ms`.
void showLowBattery(lgfx::LovyanGFX& g, uint32_t ms);

}  // namespace bms::ui
