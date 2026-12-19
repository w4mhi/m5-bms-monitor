#include "ui/Hud.h"
#include "ui/SetupScreen.h"

namespace bms::ui::hud {

namespace {

const chrome::ChromeStyle& style() {
  // font, barFont, barExtra, text, label, accent, barText, rule, ruleAccent, ruleY, barLine, barLineY, levels
  static const chrome::ChromeStyle s{kSmall, kSmall, 2,
                                     kText, kLabel, kCyan, kLabel,
                                     kCyanDim, kCyan, kHeaderH, kCyanDim, kBarY - 1,
                                     kGreen, kAmber, kRed, kGrey};
  return s;
}

}  // namespace

void drawHeader(lgfx::LovyanGFX& g, const Model& m) { chrome::drawHeader(g, m, style()); }

void drawButtonBar(lgfx::LovyanGFX& g, const Model& m) { chrome::drawButtonBar(g, m, style()); }

namespace {

// Cyan corner brackets 4 px outside the QR code's white square.
void qrBrackets(lgfx::LovyanGFX& g, int x, int y, int side) { brackets(g, x - 4, y - 4, side + 8, side + 8, kCyan); }

const setup::Style& setupStyle() {
  // The code in Orbitron struck 2x2 like num(): at 24 px, then at 15/16 of it, where any code fits (152 px wide).
  // Its digits are rows 7..23 below the text top at 24 px, 6..21 at 15/16, plus the strike's row.
  static const setup::Font kBig[] = {{kNum24, 1.0f, 0, true, 7, 18}, {kNum24, 0.9375f, 0, true, 6, 17}};
  // title, label (Font0: caps rows 0..6), value (8x16: caps rows 2..11), big, count, colours, upper, frame
  static const setup::Style s{nullptr, {kTiny, 1.0f, 1, false, 0, 7}, {kSmall, 1.0f, 0, false, 2, 10}, kBig, 2,
                              kCyan, kLabel, kText, true, qrBrackets};
  return s;
}

class HudRenderer final : public ThemeRenderer {
 public:
  const Palette& palette() const override { return hud::palette(); }
  int contentTop() const override { return kContentTop; }
  int contentBottom() const override { return kContentBottom + 1; }
  void drawHeader(lgfx::LovyanGFX& g, const Model& m) const override { hud::drawHeader(g, m); }
  void drawView(lgfx::LovyanGFX& g, std::vector<Hit>& hits, std::vector<PulseCell>&, const Model& m) const override {
    hud::drawView(g, hits, m);
  }
  void drawButtonBar(lgfx::LovyanGFX& g, const Model& m) const override { hud::drawButtonBar(g, m); }
  void drawSetupScreen(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m) const override {
    setup::draw(g, m.status.setup, setupStyle(), kContentTop, kContentBottom + 1);
    hits.push_back({0, kContentTop, 320, kContentBottom + 1 - kContentTop, Action::None, 0});
  }
};

}  // namespace

const ThemeRenderer& renderer() {
  static const HudRenderer r;
  return r;
}

}  // namespace bms::ui::hud
