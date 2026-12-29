#pragma once
#include <M5GFX.h>

// The old instruments of the Meter theme, for both devices: a printed face with a bulb behind it, and glass bulbs.
namespace bms::ui::retro {

constexpr uint16_t rgb(int r, int g, int b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
constexpr uint16_t kFrame = rgb(0x0B, 0x0A, 0x09);
constexpr uint16_t kCream = rgb(0xED, 0xE2, 0xC8);
constexpr uint16_t kDull = rgb(0xD3, 0xCA, 0xB0);    // the face of a battery without a link
constexpr uint16_t kInk = rgb(0x26, 0x1A, 0x10);
constexpr uint16_t kInkSoft = rgb(0x58, 0x46, 0x30);
constexpr uint16_t kHub = rgb(0x1C, 0x18, 0x14);
constexpr uint16_t kNeedle = rgb(0xA8, 0x1C, 0x14);  // also the low zone and alerts on a face
constexpr uint16_t kArc = rgb(0xC4, 0xBB, 0xA5);
constexpr uint16_t kLampOff = rgb(0x4A, 0x45, 0x40);

// Ages a finished face (its inside, printed on kCream or, dull, on kDull) and lights it: the ink is worn and smeared in
// patches, and an old bulb glows behind the middle, or is out on a dull face. Draw what stands in front of it after.
void lightFace(M5Canvas& canvas, int x, int y, int w, int h, bool dull);
// Part of a ring between the radii r0 and r1, from angle a0 to a1 clockwise from upright, with blended edges.
void faceArc(lgfx::LovyanGFX& gfx, int cx, int cy, float r0, float r1, float a0, float a1, uint16_t col, uint16_t face);
// Glass bulbs kPitch apart on the colour bg, centred on row `mid`. state: 0 out, 1 amber, 2 red.
void glassBulbs(lgfx::LovyanGFX& gfx, int x, int mid, int w, float part, int state, uint16_t bg, int kPitch);

}  // namespace bms::ui::retro
