#pragma once
#include <M5GFX.h>
#include "core/DemoData.h"

// The setup screen (BMS-69): the QR code on white at the left; what to scan, open or type in a column on the right;
// the countdown at the bottom. One layout for HUD, Neon and Classic, each in its own fonts and colours (Style).
namespace bms::ui::setup {

// A text role in one font, drawn from its top-left at text size `size`, letter-spaced by `extra` px (0: as one
// string). `strike` draws it 2x2 so a light face reads as bold, 1 px wider and taller. Its caps (or digits) sit on
// rows capTop .. capTop + capH - 1 below the text top, the strike included.
struct Font {
  const lgfx::IFont* font;
  float size;
  int extra;
  bool strike;
  int capTop, capH;
};

struct Style {
  const Font* title;  // the column's first line (Classic); nullptr: the header shows it (HUD, Neon)
  Font label, value;
  const Font* big;  // the code: the first of bigCount fonts (largest first) in which any code of its length fits
  int bigCount;
  uint16_t titleCol, labelCol, valueCol;  // the code is in valueCol
  bool upper;  // texts in upper case (HUD, Neon), else in sentence case (Classic)
  // Drawn first, around the white square of side `side` px at (x, y); nullptr: nothing.
  void (*frame)(lgfx::LovyanGFX& g, int x, int y, int side);
};

// "Web setup" (home), "Setup hotspot", "" when Off.
const char* title(websetup::Mode mode);
// The screen in content rows top .. bottom - 1, over the theme's background.
void draw(lgfx::LovyanGFX& g, const SetupView& v, const Style& s, int top, int bottom);

}  // namespace bms::ui::setup
