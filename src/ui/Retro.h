#pragma once
#include <M5GFX.h>
#include <string>
#include <vector>
#include "ui/Chrome.h"
#include "ui/SetupScreen.h"
#include "ui/ThemeRenderer.h"
#include "ui/Ui.h"

// The Core2's Matrix, Meter and Nixie themes. They share the header, the button bar, the menus and the cells page
// (Retro.cpp); each draws its own overviews and single view. What they are made of is in ui/retro/, shared with the Tab5.
namespace bms::ui::retro {

constexpr int kContentTop = 20, kContentBottom = 221;  // rows 20..220; the header's rule is row 18, the bar's 221

// A font with its baseline and capital height in rows from the text top.
struct Face {
  const lgfx::IFont* font;
  int base, cap;
};

struct Look {
  uint16_t bg, card, edge, text, label, accent, green, amber, red, grey, track;
  Face tag, small, medium;
  bool dots;  // Matrix: wide letters, so shorter words
};

class RetroRenderer : public ThemeRenderer {
 public:
  RetroRenderer(const Look& look, const setup::Style& setupStyle);
  const Palette& palette() const override { return palette_; }
  int contentTop() const override { return kContentTop; }
  int contentBottom() const override { return kContentBottom; }
  void drawHeader(lgfx::LovyanGFX& g, const Model& m) const override { chrome::drawHeader(g, m, chrome_); }
  void drawButtonBar(lgfx::LovyanGFX& g, const Model& m) const override { chrome::drawButtonBar(g, m, chrome_); }
  void drawView(lgfx::LovyanGFX& g, std::vector<Hit>& hits, std::vector<PulseCell>&, const Model& m) const override;
  void drawSetupScreen(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m) const override;

 protected:
  const Look& k_;

  virtual void drawPair(lgfx::LovyanGFX& g, const Model& m) const = 0;    // two batteries, side by side
  virtual void drawFour(lgfx::LovyanGFX& g, const Model& m) const = 0;    // three or four; the hits are 2x2 or rows
  virtual void drawSingle(lgfx::LovyanGFX& g, const Model& m, const BatteryView& b) const = 0;
  // A cell's bar w px wide centred on row mid; state: 0 no link, 1 in range, 2 out of range.
  virtual void cellBar(lgfx::LovyanGFX& g, const BatteryView& b, int x, int mid, int w, float part, int state) const = 0;
  virtual bool rows() const { return false; }  // drawFour has a row each, not 2x2

  // Text with its capitals' top row at capTop; align: 0 left of x, 1 centred, 2 ending at x. Returns the width.
  static int width(lgfx::LovyanGFX& g, const Face& f, const std::string& s);
  static int text(lgfx::LovyanGFX& g, const Face& f, const std::string& s, int x, int capTop, uint16_t col, int align = 0);
  static std::string fit(lgfx::LovyanGFX& g, const Face& f, const std::string& s, int maxW);
  void card(lgfx::LovyanGFX& g, int x, int y, int w, int h) const;
  uint16_t colour(const BatteryView& b) const;  // red with an alert, amber discharging, grey without a link, else green
  static std::string age(const BatteryView& b);  // "12 MIN AGO", "NO READING"
  // "FULL IN" / "LEFT" and the time, both empty when neither charging nor discharging.
  static std::string estimate(const BatteryView& b, bool label);

 private:
  Palette palette_;
  chrome::ChromeStyle chrome_;
  const setup::Style& setup_;
  void drawCells(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m, int idx) const;
};

const ThemeRenderer& matrixRenderer();
const ThemeRenderer& meterRenderer();
const ThemeRenderer& nixieRenderer();

}  // namespace bms::ui::retro
