#pragma once
#include <M5GFX.h>
#include <string>

// Nixie tubes, neon bulbs and glowing text for the Nixie theme on both devices. Everything stands on a plain colour bg.
namespace bms::ui::retro {

struct TubeKit {
  int base;   // height of the socket below the glass
  int gap;    // between two tubes; half of it on each side belongs to the tube's picture
  int point;  // width of a neon bulb between two tubes
};

// Glowing text, its capitals' top row at capTop, in a font with that baseline and capital height. align: 0 left of x,
// 1 centred, 2 ending at x. Returns the text's width.
int glowText(lgfx::LovyanGFX& gfx, const lgfx::IFont* f, int base, int cap, const std::string& s, int x, int capTop, uint16_t bg,
             bool red, int align);
void tube(lgfx::LovyanGFX& gfx, const TubeKit& kit, const lgfx::IFont* f, int x, int y, int w, int h, char ch, bool lit, bool red,
          uint16_t bg);
void neonPoint(lgfx::LovyanGFX& gfx, const TubeKit& kit, int x, int y, int h, bool lit);
void tubeBoard(lgfx::LovyanGFX& gfx, const TubeKit& kit, int x, int y, int w);
void neonBar(lgfx::LovyanGFX& gfx, int x, int y, int w, int h, float part, int state, uint16_t bg);

}  // namespace bms::ui::retro
