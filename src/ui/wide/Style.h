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
// Each role in the theme last given to skinOf():  Neon            HUD
const Font& tag();     // labels                   Orbitron 18     Share Tech Mono 20
const Font& title();   // names, clock             Orbitron 30     Share Tech Mono 34
const Font& small();   // text, buttons            Rajdhani 28     Share Tech Mono 26
const Font& medium();  // values                   Rajdhani 42     Orbitron 36
const Font& big();     // "0-9%-+.:>hmFULIDE "     Rajdhani 64     Orbitron 54
const Font& huge();    // "0-9-"                   Rajdhani 170    Orbitron 100

struct Skin {
  uint16_t bg, card, edge, button, text, label, accent, rule, green, amber, red, grey, blue, track;
  bool hud;
  uint16_t level(view::Signal s) const;
  uint16_t battery(const BatteryView& b) const;  // by charge and alerts (view::socLevel)
};
const Skin& skinOf(ThemeId id);  // also selects its fonts

}  // namespace bms::ui::wide
