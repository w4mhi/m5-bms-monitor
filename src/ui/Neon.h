#pragma once
#include <M5GFX.h>
#include <string>
#include <vector>
#include "core/ViewMath.h"
#include "ui/Chrome.h"
#include "ui/NeonFonts.h"
#include "ui/ThemeRenderer.h"
#include "ui/Ui.h"

namespace bms::ui::neon {

// Palette (RGB -> RGB565).
constexpr uint16_t kBg = 0x0822;          // #0A0612 background
constexpr uint16_t kPanel = 0x1044;       // #150B22 menu buttons, list rows
constexpr uint16_t kMagenta = 0xF95A;     // #FF2BD6 titles, MODE, bar line, menu outlines
constexpr uint16_t kMagentaDim = 0x58AA;  // #5C1450 header rule, floor grid, magenta halos
constexpr uint16_t kText = 0xF77F;        // #F4EEFF values
constexpr uint16_t kLabel = 0xBD3B;       // #B8A6D9 labels, units
constexpr uint16_t kGreen = 0x3FF1;       // #39FF88 battery >= 50 %, WiFi good, cells in range
constexpr uint16_t kAmber = 0xFE06;       // #FFC233 battery < 50 %, fair signal
constexpr uint16_t kRed = 0xF9CB;         // #FF3B5C alerts, poor signal, cells out of range
constexpr uint16_t kGrey = 0x6B10;        // #6E6382 no link, waiting, unknown
constexpr uint16_t kBlue = 0x4D1F;        // #4DA3FF BT signal good
constexpr uint16_t kTrack = 0x1886;       // #1E1030 unlit battery segments

constexpr int kHeaderH = 18;   // y 0..17, rule at 18
constexpr int kContentTop = 20;
constexpr int kContentBottom = 221;
constexpr int kBarY = 222;     // button bar y 222..239, magenta line at 221

const Palette& palette();
const ThemeRenderer& renderer();
uint16_t levelColor(view::Signal s);  // Good green, Fair amber, Poor red, None grey
uint16_t bleColor(view::Signal s);    // BT: Good is blue, else as levelColor
uint16_t batteryColor(const BatteryView& b);  // levelColor(view::socLevel(look, soc))

// Chrome (NeonChrome.cpp)
void drawHeader(lgfx::LovyanGFX& g, const Model& m);
void drawButtonBar(lgfx::LovyanGFX& g, const Model& m);

// Widgets (NeonWidgets.cpp). Smooth fonts are drawn with a transparent background, so glyph edges blend with
// what is already drawn (halos, the floor grid).
// Text in a smooth font with its top-left at (x, top); returns the width. glowText first draws the text in
// blend565(col, kBg, 160) at (+-2, 0), (0, +-2) and (+-1, +-1), then in col.
int textW(lgfx::LovyanGFX& g, const lgfx::IFont* f, const std::string& s);
int text(lgfx::LovyanGFX& g, const lgfx::IFont* f, const std::string& s, int x, int top, uint16_t col);
int glowText(lgfx::LovyanGFX& g, const lgfx::IFont* f, const std::string& s, int x, int top, uint16_t col);
// Rounded outline 2 px thick in col with a 2 px halo outside it in blend565(col, kBg, 160); the inside is
// filled with kBg, so draw the frame before its content.
void glowFrame(lgfx::LovyanGFX& g, int x, int y, int w, int h, int r, uint16_t col);
// Pill: rounded outline (radius h/2) in col, glyph for the look, then the text in smallFont(), all in col.
int pill(lgfx::LovyanGFX& g, int x, int y, view::Look l, const std::string& s, uint16_t col);  // returns width
int pillW(lgfx::LovyanGFX& g, view::Look l, const std::string& s);
void glyph(lgfx::LovyanGFX& g, view::Look l, int x, int yMid, uint16_t col);  // ▲ ▼ ■ ! 7 px wide
using chrome::dashedRect;
// Battery icon: a glowFrame body (radius 4) with its nub in col (vertical: centred on top, w/3 x 6 px; horizontal:
// on the right, 6 x h/3) and `segments` cells inside it (3 px from the outline, 3 px apart), lit from the bottom
// (vertical) or the left. Lit cells are col with a 1 px highlight blend565(col, kText, 80) on their top and left
// edges, unlit ones kTrack; cell `pulseSeg` (-1 = none) is drawPulseCell at `pulse` and is added to `pulses`.
void battery(lgfx::LovyanGFX& g, int x, int y, int w, int h, bool vertical, int segments, int lit, uint16_t col,
             int pulseSeg, int pulse, std::vector<PulseCell>& pulses);
// A battery's pulse cell at `level` (0..255): unlit, in blend565(kTrack, cell.col, level). battery() draws it with
// this in a full frame and drawPulse in a pulse-only one, so both give the same pixels at the same level.
void drawPulseCell(lgfx::LovyanGFX& g, const PulseCell& cell, int level);
// The large charge/discharge mark (markOf) in batteryColor: a fillMark w x h centred on cx, top row at `top`, over a
// halo in blend565(col, kBg, 160) (the same fillMark 3 px wider on each side and 2 px taller above and below). ▲ while
// charging; ▼ while discharging, drawn only when blinkOn (view::markShown); nothing when idle, stale or waiting.
void directionMark(lgfx::LovyanGFX& g, const BatteryView& b, bool blinkOn, int cx, int top, int w, int h);

// Views (NeonViews.cpp). drawView adds each pulse cell it draws to `pulses`; drawPulse redraws those cells alone
// at the level m.pulse gives (a pulse-only frame).
void drawView(lgfx::LovyanGFX& g, std::vector<Hit>& hits, std::vector<PulseCell>& pulses, const Model& m);
void drawPulse(lgfx::LovyanGFX& g, const std::vector<PulseCell>& pulses, const Model& m);

}  // namespace bms::ui::neon
