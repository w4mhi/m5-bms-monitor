#pragma once
#include <M5GFX.h>
#include <string>
#include "core/ViewMath.h"
#include "ui/UiTypes.h"

// The status header and the button bar, shared by HUD and Neon: same layout and rules, each theme's own fonts and
// colours. Also the small text, glyph and bar helpers they draw with.
namespace bms::ui::chrome {

struct ChromeStyle {
  const lgfx::IFont* font;     // header text
  const lgfx::IFont* barFont;  // button bar labels
  int barExtra;                // letter spacing of the bar labels
  uint16_t text;               // clock, NET with a reading
  uint16_t label;              // menu name, NET without a reading, device battery when its reading failed (-1)
  uint16_t accent;             // busy text, bolt, the setup screen's title, MODE / CLOSE
  uint16_t barText;            // PREV, NEXT, BACK and their triangles
  uint16_t rule;               // line under the header
  uint16_t ruleAccent;         // the clock's underline
  int ruleY;                   // row of the header rule
  uint16_t barLine;            // line above the button bar
  int barLineY;                // its row
  // Level colours: WiFi signal and battery state (view::Signal / view::socLevel); green and red also MQTT's M,
  // NO SD, amber the clock until it is valid. The device battery is green/amber/red by charge.
  uint16_t green, amber, red, grey;
};

// Letter-spaced text with the current font, one (UTF-8) character at a time; datum top-left. Returns the drawn width.
int spaced(lgfx::LovyanGFX& g, const char* text, int x, int y, int extra);
int spacedWidth(lgfx::LovyanGFX& g, const char* text, int extra);
void glyph(lgfx::LovyanGFX& g, view::Look l, int x, int yMid, uint16_t col);  // ▲ ▼ ■ ! drawn 7 px wide
void dashedRect(lgfx::LovyanGFX& g, int x, int y, int w, int h, uint16_t col);  // 4 px dashes, 3 px gaps
// A bar of `segments` cells `gap` px apart, the first `lit` in col and the rest in track. Every cell is
// (w - gap * (segments - 1)) / segments px wide; any rounding is left over on the right.
void segBar(lgfx::LovyanGFX& g, int x, int y, int w, int h, int segments, int lit, uint16_t col, uint16_t track,
            int gap);
std::string upper(std::string s);

// y 0..17 and the rule: clock, WiFi icon, M, device battery, NO SD; on the right the busy text, the setup screen's
// title (WEB SETUP, SETUP HOTSPOT), the menu name, NET on the overview, or the glyph and state of the battery on
// screen.
void drawHeader(lgfx::LovyanGFX& g, const Model& m, const ChromeStyle& s);
// The line and y 222..239: PREV MODE NEXT on views, BACK CLOSE (NEXT on Settings) in menus, CLOSE alone on the
// setup screen.
void drawButtonBar(lgfx::LovyanGFX& g, const Model& m, const ChromeStyle& s);

}  // namespace bms::ui::chrome
