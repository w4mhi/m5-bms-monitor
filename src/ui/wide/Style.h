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
  int dots = 0;  // Matrix: not a font but 5x7 dots this many pixels apart
};
// Each role in the theme last given to skinOf():  Neon            HUD                  Meter: Barlow Condensed
const Font& tag();     // labels                   Orbitron 18     Share Tech Mono 20   24
const Font& title();   // names, clock             Orbitron 30     Share Tech Mono 34   36
const Font& small();   // text, buttons            Rajdhani 28     Share Tech Mono 26   30
const Font& medium();  // values                   Rajdhani 42     Orbitron 36          46
const Font& big();     // "0-9%-+.:>hmFULIDE "     Rajdhani 64     Orbitron 54          64
const Font& nixieDigits();  // Nixie: Josefin Sans 96, "0-9-"; its other roles are 20, 32, 27, 40, 62 and 160
const Font& huge();    // "0-9-"                   Rajdhani 170    Orbitron 100         64

struct Skin {
  uint16_t bg, card, edge, button, text, label, accent, rule, green, amber, red, grey, blue, track;
  bool hud, meter, nixie, matrix;
  uint16_t level(view::Signal s) const;
  uint16_t battery(const BatteryView& b) const;  // by charge and alerts (view::socLevel)
};
const Skin& skinOf(ThemeId id);  // also selects its fonts

}  // namespace bms::ui::wide
