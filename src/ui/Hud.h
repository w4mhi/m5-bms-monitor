#pragma once
#include <M5GFX.h>
#include <array>
#include <string>
#include <vector>
#include "core/ViewMath.h"
#include "ui/Chrome.h"
#include "ui/ThemeRenderer.h"
#include "ui/Ui.h"

namespace bms::ui::hud {

// Palette from the mockup (RGB -> RGB565).
constexpr uint16_t kBg = 0x0041;      // #04080C
constexpr uint16_t kCyan = 0x269D;    // #22D3EE
constexpr uint16_t kCyanDim = 0x09C8; // #0E3B47
constexpr uint16_t kText = 0xE7BF;    // #E6F6FA
constexpr uint16_t kLabel = 0x7D15;   // #7FA3AE
constexpr uint16_t kAmber = 0xFD84;   // #FFB020
constexpr uint16_t kRed = 0xFA69;     // #FF4D4F
constexpr uint16_t kGrey = 0x5B4E;    // #5B6B73
constexpr uint16_t kGreen = 0x3F4A;   // #3CE852 (WiFi good)
constexpr uint16_t kBlue = 0x4D1F;    // #4DA3FF (BT good)
constexpr uint16_t kPanel = 0x08A3;   // #08141A (menu button and list-row fill)

constexpr int kHeaderH = 18;   // y 0..17, rule at 18
constexpr int kBarY = 222;     // button bar y 222..239
constexpr int kContentTop = 20;
constexpr int kContentBottom = 221;

// Fonts. Bitmap fonts are drawn from their top-left: AsciiFont8x16 caps sit on rows 2..11 of the 16 px cell,
// Font0 caps on rows 0..6. Orbitron is drawn on its baseline: digits rise 17 px (24) or 24 px (32) above it.
const lgfx::IFont* const kSmall = &fonts::AsciiFont8x16;
const lgfx::IFont* const kTiny = &fonts::Font0;
const lgfx::IFont* const kNum24 = &fonts::Orbitron_Light_24;
const lgfx::IFont* const kNum32 = &fonts::Orbitron_Light_32;
constexpr int kSepW = 12;  // " · " between two parts of a line

const Palette& palette();
uint16_t signalColor(view::Signal s);
uint16_t bleColor(view::Signal s);  // BT: Good is blue, else as signalColor

// Primitives (HudPrimitives.cpp)
void brackets(lgfx::LovyanGFX& g, int x, int y, int w, int h, uint16_t col, int len = 10);
using chrome::dashedRect;
// 270-degree gauge open at the bottom: track in kCyanDim, value arc in col, ticks every 27 degrees outside.
void gauge(lgfx::LovyanGFX& g, int cx, int cy, int r, int thick, int socPct, uint16_t col);
using chrome::segBar;  // HUD bars: unlit cells in kCyanDim
using chrome::glyph;  // ▲ ▼ ■ ! drawn 7 px wide
void degree(lgfx::LovyanGFX& g, int x, int y, uint16_t col);                  // small ring, top-left at x,y
// Letter-spaced text with the current font; returns the drawn width. Datum is top-left.
using chrome::spaced;
using chrome::spacedWidth;

// Widgets shared by the views (HudWidgets.cpp)
using chrome::upper;
// Gauge, brackets, SOC %, segment bar and state tag: green/amber/red by charge level (view::socLevel).
uint16_t batteryColor(const BatteryView& b);
// Text in font f, letter-spaced by `extra` px, with its top-left at (x, top); text() returns the width.
int textW(lgfx::LovyanGFX& g, const lgfx::IFont* f, const std::string& s, int extra = 0);
int text(lgfx::LovyanGFX& g, const lgfx::IFont* f, const std::string& s, int x, int top, uint16_t col, int extra = 0);
// bms::fitText measured as text() draws it: cut by whole UTF-8 characters, with "..".
std::string fitText(lgfx::LovyanGFX& g, const lgfx::IFont* f, const std::string& s, int maxW, int extra);
// Orbitron text standing on `baseline`, struck 2x2 so the Light face reads as bold; num() returns the advance width.
int numW(lgfx::LovyanGFX& g, const lgfx::IFont* f, float size, const std::string& s);
int num(lgfx::LovyanGFX& g, const lgfx::IFont* f, float size, const std::string& s, int x, int baseline, uint16_t col);
void sepDot(lgfx::LovyanGFX& g, int x, int yMid, uint16_t col, int w = kSepW);  // the "·" of a gap w px wide at x

// The SOC number with a small % sign, or "--" while there is no reading.
struct NumStyle {
  const lgfx::IFont* font;
  float size;
  int digitH;  // digit height at this size
};
int socW(lgfx::LovyanGFX& g, const NumStyle& st, const BatteryView& b);
// Left edge at x; the digits' ink spans baseline - digitH - 1 .. baseline - 1. Returns the width.
int socAt(lgfx::LovyanGFX& g, const NumStyle& st, const BatteryView& b, int x, int baseline, uint16_t numCol,
          uint16_t pctCol);
// Centred on (cx, cy + dy) in the first style whose box fits a circle of radius `fit` around (cx, cy).
void socInGauge(lgfx::LovyanGFX& g, int cx, int cy, int dy, int fit, const NumStyle* styles, int count,
                const BatteryView& b, uint16_t numCol, uint16_t pctCol);
// The large charge/discharge mark (markOf) in batteryColor: a fillMark w x h centred on cx, top row at `top`. ▲ while
// charging; ▼ while discharging, drawn only when blinkOn (view::markShown); nothing when idle, stale or waiting.
void directionMark(lgfx::LovyanGFX& g, const BatteryView& b, bool blinkOn, int cx, int top, int w, int h);

// Name on the left, glyph and state on the right, both in kSmall.
void titleRow(lgfx::LovyanGFX& g, const BatteryView& b, view::Look l, int left, int right, int top);
// "20Ah · BT -67dBm": `x` is the left edge, or the centre when `centred`.
void infoLine(lgfx::LovyanGFX& g, const BatteryView& b, int x, int top, bool centred);

// A number in kSmall followed by its unit in kLabel; a temperature unit gets the degree ring.
struct Value {
  std::string num;
  std::string unit;
  bool degree;
  uint16_t col;
};
// Voltage, signed current (in the flow colour), unsigned power and the hottest temperature; "--" without a reading.
std::array<Value, 4> valueRows(const BatteryView& b, TempUnit u);
int valueW(lgfx::LovyanGFX& g, const Value& v);
void drawValue(lgfx::LovyanGFX& g, const Value& v, int x, int top);

// Chrome (HudChrome.cpp)
void drawHeader(lgfx::LovyanGFX& g, const Model& m);
void drawButtonBar(lgfx::LovyanGFX& g, const Model& m);

// Views (HudViews.cpp): the overview for 0, 1, 2 and 3-4 batteries, the single view and the cells page.
void drawView(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m);
const ThemeRenderer& renderer();

}  // namespace bms::ui::hud
