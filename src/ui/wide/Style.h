#pragma once
#include <M5GFX.h>
#include "core/Settings.h"
#include "core/ViewMath.h"
#include "ui/UiTypes.h"

namespace bms::ui::wide {

// A smooth font: its baseline and capital height in rows from the text top.
struct Font {
  const lgfx::IFont* font;
  int base, cap;
};
const Font& tag();     // Orbitron 18: labels
const Font& title();   // Orbitron 30: names, clock
const Font& small();   // Rajdhani 28: text, buttons
const Font& medium();  // Rajdhani 42: values
const Font& big();     // Rajdhani 64: digits and "%-+.:>hmFULIDE " only
const Font& huge();    // Rajdhani 170: digits and "-" only

struct Skin {
  uint16_t bg, card, edge, button, text, label, accent, rule, green, amber, red, grey, blue, track;
  uint16_t level(view::Signal s) const;
  uint16_t battery(const BatteryView& b) const;  // by charge and alerts (view::socLevel)
};
const Skin& skinOf(ThemeId id);

}  // namespace bms::ui::wide
