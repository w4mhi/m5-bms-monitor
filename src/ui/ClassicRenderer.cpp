#include "ui/ClassicRenderer.h"
#include "core/ViewMath.h"
#include "ui/SetupScreen.h"
#include "ui/Ui.h"

namespace bms::ui {

namespace {

constexpr int kSetupBarY = 222;  // the setup screen's Close strip: y 222..239, below its content

const setup::Style& setupStyle() {
  // Font2 caps on rows 3..12 below the text top; Font4 caps on rows 1..18, digits on rows 2..18.
  static const setup::Font kTitle{&fonts::Font4, 1.0f, 0, false, 1, 18};
  static const setup::Font kBig[] = {{&fonts::Font4, 1.0f, 0, false, 2, 17}};
  // title, label, value, big, count, colours, upper, frame
  static const setup::Style s{&kTitle, {&fonts::Font2, 1.0f, 0, false, 3, 10}, {&fonts::Font2, 1.0f, 0, false, 3, 10},
                              kBig, 1, theme::kAccent, theme::kMuted, theme::kText, false, nullptr};
  return s;
}

}  // namespace

const Palette& ClassicRenderer::palette() const { return classicPalette(); }
int ClassicRenderer::contentTop() const { return kTop; }
int ClassicRenderer::contentBottom() const { return 240; }
void ClassicRenderer::drawHeader(lgfx::LovyanGFX&, const Model& m) const { ui_->drawStatus(m.status); }

void ClassicRenderer::drawView(lgfx::LovyanGFX&, std::vector<Hit>&, std::vector<PulseCell>&, const Model& m) const {
  if (view::shownBattery(m.view, static_cast<int>(m.batteries.size())) < 0) ui_->drawHome(m);
  else ui_->drawDetail(m);
}

void ClassicRenderer::drawButtonBar(lgfx::LovyanGFX& g, const Model& m) const {
  if (m.status.setup.mode == websetup::Mode::Off) return;
  g.fillRect(0, kSetupBarY, g.width(), g.height() - kSetupBarY, theme::kPanel);
  g.setFont(&fonts::Font2);
  g.setTextSize(1);
  g.setTextColor(theme::kAccent);
  g.setTextDatum(middle_center);
  g.drawString("Close", g.width() / 2, (kSetupBarY + g.height()) / 2);
}

void ClassicRenderer::drawSetupScreen(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m) const {
  setup::draw(g, m.status.setup, setupStyle(), kTop, kSetupBarY);
  hits.push_back({0, kTop, 320, 240 - kTop, Action::None, 0});
}

}  // namespace bms::ui
