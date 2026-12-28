#pragma once
#include <M5GFX.h>
#include <string>
#include <vector>
#include "core/ViewMath.h"
#include "ui/ClassicRenderer.h"
#include "ui/Theme.h"
#include "ui/UiTypes.h"

namespace bms::ui {

constexpr int kStatusH = 22;
constexpr int kTop = 24;  // content starts below the status bar

// Colours and fonts of the shared menu screens (Settings, Alerts, Pair) for the active theme.
struct Palette {
  uint16_t bg, panel, button, buttonEdge, text, muted, accent, ok, warn, alert, stale;
  const lgfx::IFont* label;      // row labels
  const lgfx::IFont* labelBold;  // button text and values
  bool squareButtons;            // HUD: square outlined; Classic: rounded filled
};
const Palette& classicPalette();

std::string fmt(const char* format, ...) __attribute__((format(printf, 1, 2)));
uint16_t socColor(int soc, bool stale);
// Sets the first font whose rendering of `text` fits `maxW` (the last one if none does); returns its index.
size_t fitFont(lgfx::LovyanGFX& g, const lgfx::IFont* const* fonts, size_t count, const char* text, int maxW);
// Top row of an h-row mark centred on the digits (and caps) of GFX font f when its text is drawn with a top datum at
// textTop.
int markTopOnDigits(const lgfx::GFXfont& f, int textTop, int h);

// A battery's state as the three themes draw it.
view::Look lookOf(const BatteryView& b);  // view::look
view::Mark markOf(const BatteryView& b);  // view::directionMark: layout keeps its room unless None
bool linkDown(const BatteryView& b);      // stale, or no reading yet: values turn grey
TempUnit unitOf(const Model& m);          // the unit on screen: the setting, or a demo unit (Model::unit)
// The direction mark's triangle in col: w x h, centred on cx (columns cx - w/2 .. cx - w/2 + w - 1), top row at
// `top`; ▲ when up, else ▼. An even width gets a 2 px tip from two odd-width triangles one pixel apart: one triangle
// with a single tip pixel would come out lopsided.
void fillMark(lgfx::LovyanGFX& g, bool up, int cx, int top, int w, int h, uint16_t col);

// Draws a Model into an off-screen canvas, pushes it, and remembers the touch areas.
class Ui {
 public:
  Ui() = default;
  Ui(const Ui&) = delete;
  Ui& operator=(const Ui&) = delete;
  void begin();
  void render(const Model& m);  // a full frame: draws everything, pushes the whole sprite
  // A pulse-only frame (view::pulseOnlyFrame): redraws the pulse cells of the last full frame at m.pulse and pushes
  // only their rects. Returns false, drawing nothing, without such cells (hasPulseCells).
  bool renderPulse(const Model& m);
  // The sprite holds a full frame with pulse cells that renderPulse can redraw alone: none after a startup screen,
  // on the setup screen (it has none) or without a sprite.
  bool hasPulseCells() const { return canvas_ && !pulses_.empty(); }
  void showSplash(const std::string& status);  // startup screen: logo, callsign, status line
  Hit hitAt(int x, int y) const;
  M5Canvas* canvas() { return canvas_; }  // nullptr when drawing straight to the display
  bool animates(ThemeId id) const { return renderer(id).animates(); }

 private:
  friend class ClassicRenderer;
  ClassicRenderer classic_{*this};  // holds a back-pointer to this Ui, so Ui is not copyable
  M5Canvas* canvas_ = nullptr;
  lgfx::LovyanGFX* gfx_ = nullptr;  // the sprite, or the display if the sprite could not be allocated
  std::vector<Hit> hits_;
  std::vector<PulseCell> pulses_;                  // the pulse cells of the last full frame (renderPulse)
  const ThemeRenderer* pulseRenderer_ = nullptr;  // the theme that drew them
  bool splashLogoDrawn_ = false;  // the startup screen's logo is on screen: showSplash repaints the status strip only
  const Palette* pal_ = &classicPalette();
  int top_ = kTop;     // first content row of the active theme
  int bottom_ = 240;   // content ends above this row

  const char* const* sideLabels_ = nullptr;  // the button strip on the panel (drawSideButtons); nullptr = none drawn
  ThemeId sideTheme_ = ThemeId::Hud;

  void push();                             // the sprite to the panel, at board::screenMap()
  void drawSideButtons(const Model& m);  // the buttons A, B, C where the board has none (board::drawsButtons)
  const ThemeRenderer& renderer(ThemeId id) const;
  void addHit(int x, int y, int w, int h, Action a, int arg = 0);
  void button(int x, int y, int w, int h, const char* label, Action a, int arg = 0);  // in pal_->button
  void button(int x, int y, int w, int h, const char* label, Action a, int arg, uint16_t color);
  void stepperRow(int y, const char* label, const std::string& value, Action down, Action up, int arg = 0, int h = 30);
  void toggleRow(int y, const char* label, bool on, Action a);
  // The large charge/discharge mark (markOf) in `col`: a fillMark w x h centred on cx, top row at `top`. ▲ while
  // charging; ▼ while discharging, drawn only when blinkOn (view::markShown); nothing when idle, stale or waiting.
  void directionMark(const BatteryView& b, bool blinkOn, int cx, int top, int w, int h, uint16_t col);
  void drawStatus(const StatusView& s);
  void drawHome(const Model& m);
  void drawCard(int x, int y, int w, int h, const BatteryView& b, int index, TempUnit unit, bool blinkOn);
  void drawDetail(const Model& m);
  void drawCellBars(int x, int y, int w, int h, const BatteryReading& r);
  void drawPair(const Model& m);
  void drawSettings(const Model& m);
  void drawAlerts(const Model& m);
};

}  // namespace bms::ui
