// Neon's menu palette, header, button bar and setup screen style, and the renderer that ties them to the views.
#include "ui/Chrome.h"
#include "ui/Neon.h"
#include "ui/SetupScreen.h"

namespace bms::ui::neon {

namespace {

const chrome::ChromeStyle& style() {
  // font, barFont, barExtra, text, label, accent, barText, rule, ruleAccent, ruleY, barLine, barLineY, levels
  static const chrome::ChromeStyle s{smallFont(), tagFont(), 2,
                                     kText, kLabel, kMagenta, kText,
                                     kMagentaDim, kMagenta, kHeaderH, kMagenta, kBarY - 1,
                                     kGreen, kAmber, kRed, kGrey};
  return s;
}

}  // namespace

const Palette& palette() {
  // bg, panel, button, buttonEdge, text, muted, accent, ok (lit toggle, "saved"), warn, alert, stale
  static const Palette p{kBg,      kPanel, kPanel, kMagenta, kText, kLabel,
                         kMagenta, kGreen, kAmber, kRed,     kGrey,
                         &fonts::AsciiFont8x16, &fonts::AsciiFont8x16, true};
  return p;
}

uint16_t levelColor(view::Signal s) {
  switch (s) {
    case view::Signal::Good: return kGreen;
    case view::Signal::Fair: return kAmber;
    case view::Signal::Poor: return kRed;
    case view::Signal::None: break;
  }
  return kGrey;
}

uint16_t bleColor(view::Signal s) { return s == view::Signal::Good ? kBlue : levelColor(s); }

uint16_t batteryColor(const BatteryView& b) { return levelColor(view::socLevel(lookOf(b), b.reading.soc_pct)); }

void drawHeader(lgfx::LovyanGFX& g, const Model& m) { chrome::drawHeader(g, m, style()); }

void drawButtonBar(lgfx::LovyanGFX& g, const Model& m) { chrome::drawButtonBar(g, m, style()); }

namespace {

// A magenta glowFrame 4 px outside the QR code's white square.
void qrOutline(lgfx::LovyanGFX& g, int x, int y, int side) {
  glowFrame(g, x - 4, y - 4, side + 8, side + 8, 4, kMagenta);
}

const setup::Style& setupStyle() {
  // The code in socFont() where it fits, else valueFont() (digits on rows 12..40 and 8..22 below the text top).
  static const setup::Font kBig[] = {{socFont(), 1.0f, 0, false, 12, 29}, {valueFont(), 1.0f, 0, false, 8, 15}};
  // title, label (tagFont(): caps rows 3..11), value (smallFont(): caps rows 5..15), big, count, colours, upper,
  // frame
  static const setup::Style s{nullptr, {tagFont(), 1.0f, 0, false, 3, 9}, {smallFont(), 1.0f, 0, false, 5, 11},
                              kBig, 2, kMagenta, kLabel, kText, true, qrOutline};
  return s;
}

class NeonRenderer final : public ThemeRenderer {
 public:
  const Palette& palette() const override { return neon::palette(); }
  int contentTop() const override { return kContentTop; }
  int contentBottom() const override { return kContentBottom + 1; }
  void drawHeader(lgfx::LovyanGFX& g, const Model& m) const override { neon::drawHeader(g, m); }
  void drawView(lgfx::LovyanGFX& g, std::vector<Hit>& hits, std::vector<PulseCell>& pulses,
                const Model& m) const override {
    neon::drawView(g, hits, pulses, m);
  }
  void drawButtonBar(lgfx::LovyanGFX& g, const Model& m) const override { neon::drawButtonBar(g, m); }
  void drawSetupScreen(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m) const override {
    setup::draw(g, m.status.setup, setupStyle(), kContentTop, kContentBottom + 1);
    hits.push_back({0, kContentTop, 320, kContentBottom + 1 - kContentTop, Action::None, 0});
  }
  bool animates() const override { return true; }
  void drawPulse(lgfx::LovyanGFX& g, const std::vector<PulseCell>& pulses, const Model& m) const override {
    neon::drawPulse(g, pulses, m);
  }
};

}  // namespace

const ThemeRenderer& renderer() {
  static const NeonRenderer r;
  return r;
}

}  // namespace bms::ui::neon
