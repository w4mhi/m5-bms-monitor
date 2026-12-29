// Nixie on the Core2: glowing digits in glass tubes, neon bars and glowing text.
#include <algorithm>
#include <cmath>
#include "ui/Retro.h"
#include "ui/SmoothFont.h"
#include "ui/fonts/josefin_sans_13.h"
#include "ui/fonts/josefin_sans_17.h"
#include "ui/fonts/josefin_sans_24.h"
#include "ui/fonts/josefin_sans_26.h"
#include "ui/fonts/josefin_sans_36.h"
#include "ui/fonts/josefin_sans_46.h"
#include "ui/fonts/josefin_sans_70.h"
#include "ui/retro/Tubes.h"

namespace bms::ui::retro {

namespace {

#define NIXIE_FONT(px) \
  const lgfx::IFont* f##px() { static SmoothFont f("Josefin" #px, kJosefin##px, sizeof kJosefin##px); return f.get(); }
NIXIE_FONT(13)
NIXIE_FONT(17)
NIXIE_FONT(24)
NIXIE_FONT(26)
NIXIE_FONT(36)
NIXIE_FONT(46)
NIXIE_FONT(70)
#undef NIXIE_FONT

const Look& look() {
  static const Look k{0x0841, 0x1881, 0x3985, 0xFF39, 0xA44F, 0xFBC5, 0xFC46, 0xD3A3, 0xF989, 0x5A68, 0x28E2,
                      {f13(), 11, 10}, {f17(), 14, 12}, {f24(), 20, 18}, false};
  return k;
}

const setup::Style& setupStyle() {
  static const setup::Font kBig[] = {{f24(), 1.0f, 0, false, 2, 18}, {f17(), 1.0f, 0, false, 2, 12}};
  static const setup::Style s{nullptr, {f13(), 1.0f, 0, false, 1, 10}, {f13(), 1.0f, 0, false, 1, 10},
                              kBig, 2, 0xFBC5, 0xA44F, 0xFF39, true, nullptr};
  return s;
}

constexpr TubeKit kKit{5, 3, 9};

class NixieRenderer final : public RetroRenderer {
 public:
  NixieRenderer() : RetroRenderer(look(), setupStyle()) {}

 private:
  void cellBar(lgfx::LovyanGFX& g, const BatteryView&, int x, int mid, int w, float part, int state) const override {
    neonBar(g, x, mid - 4, w, 9, part, state, k_.bg);
  }

  void glow(lgfx::LovyanGFX& g, const Face& f, const std::string& s, int x, int capTop, uint16_t bg, bool red, int align) const {
    glowText(g, f.font, f.base, f.cap, s, x, capTop, bg, red, align);
  }

  // Three tubes w x h and a smaller one for %; unused places stay dark.
  void charge(lgfx::LovyanGFX& g, const BatteryView& b, const lgfx::IFont* digits, const lgfx::IFont* pct, int x, int y, int w, int h,
              int pw, int ph, uint16_t bg) const {
    const bool lit = !linkDown(b), red = lookOf(b) == view::Look::Alert;
    const std::string s = lit ? fmt("%3d", b.reading.soc_pct) : "   ";
    for (int i = 0; i < 3; i++) tube(g, kKit, digits, x + i * (w + kKit.gap), y, w, h, s[i] == ' ' ? '8' : s[i], s[i] != ' ', red, bg);
    tube(g, kKit, pct, x + 3 * (w + kKit.gap), y + h - ph, pw, ph, '%', lit, red, bg);
    board(g, x, y + h, 3 * (w + kKit.gap) + pw);
  }
  void sign(lgfx::LovyanGFX& g, const BatteryView& b, const lgfx::IFont* f, int x, int y, int w, int h, uint16_t bg) const {
    const view::Mark mark = markOf(b);
    tube(g, kKit, f, x, y, w, h, mark == view::Mark::Down ? '-' : '+', mark != view::Mark::None, lookOf(b) == view::Look::Alert, bg);
    board(g, x, y + h, w);
  }
  static void board(lgfx::LovyanGFX& g, int x, int y, int w) {
    g.fillRect(x - 2, y + 2, w + 4, 4, 0x0020);
    g.drawFastHLine(x - 1, y + 2, w + 2, 0x528A);
  }
  static int state(const BatteryView& b) { return linkDown(b) ? 0 : lookOf(b) == view::Look::Alert ? 2 : 1; }
  static float part(const BatteryView& b) { return linkDown(b) ? 0 : b.reading.soc_pct / 100.0f; }

  void drawPair(lgfx::LovyanGFX& g, const Model& m) const override {
    for (int i = 0; i < 2; i++) {
      const BatteryView& b = m.batteries[i];
      const bool down = linkDown(b), red = lookOf(b) == view::Look::Alert;
      const int cx = 3 + i * 159, x = cx + 8, right = cx + 147;
      card(g, cx, 22, 155, 196);
      text(g, k_.small, fit(g, k_.small, b.entry.name, 100), x, 30, k_.label);
      charge(g, b, f46(), f17(), x, 48, 33, 58, 25, 38, k_.card);
      sign(g, b, f17(), right - 22, 28, 22, 30, k_.card);
      neonBar(g, x, 120, 139, 9, part(b), state(b), k_.card);
      const view::Readout t = view::readout(b.reading, b.hasReading, m.unit, false);
      const uint16_t col = down ? k_.grey : k_.text;
      text(g, k_.small, t.volts + " V", x, 138, col);
      text(g, k_.small, t.amps + " A", right, 138, col, 2);
      text(g, k_.small, t.watts + " W", x, 157, col);
      text(g, k_.small, t.temp + " \xC2\xB0" + view::unitLetter(m.unit), right, 157, col, 2);
      const std::string time = estimate(b, false);
      if (down || red) glow(g, k_.small, view::lookLabel(lookOf(b), b.alerts), x, 178, k_.card, true, 0);
      else if (!time.empty()) text(g, k_.tag, estimate(b, true), x, 180, k_.label);
      else text(g, k_.tag, view::stateWord(lookOf(b), b.alerts), x, 180, k_.label);
      if (down) text(g, k_.tag, age(b), right, 180, k_.label, 2);
      else if (!time.empty()) glow(g, k_.small, time, right, 178, k_.card, red, 2);
      if (b.hasReading && b.reading.cell_count > 0)
        text(g, k_.tag, fmt("%.3f - %.3f V", b.reading.cellMinMv() / 1000.0f, b.reading.cellMaxMv() / 1000.0f), x, 201, k_.label);
    }
  }

  void drawFour(lgfx::LovyanGFX& g, const Model& m) const override {
    constexpr int kW = 155, kH = 97;
    const int n = std::min<int>(m.batteries.size(), kMaxBatteries);
    for (int i = 0; i < kMaxBatteries; i++) {
      const int cx = 3 + i % 2 * 159, y = 22 + i / 2 * 100, x = cx + 7, right = cx + kW - 7;
      card(g, cx, y, kW, kH);
      if (i >= n) {
        text(g, k_.small, "EMPTY SLOT", cx + kW / 2, y + 42, k_.grey, 1);
        continue;
      }
      const BatteryView& b = m.batteries[i];
      const bool down = linkDown(b), red = lookOf(b) == view::Look::Alert;
      const int nw = text(g, k_.tag, fit(g, k_.tag, b.entry.name, 66), x, y + 8, k_.label);
      charge(g, b, f36(), f13(), x, y + 25, 23, 44, 17, 28, k_.card);
      if (down) {
        text(g, k_.tag, view::lookLabel(lookOf(b), b.alerts), right, y + 8, k_.label, 2);
        text(g, k_.tag, b.hasReading ? fmt("%lum ago", static_cast<unsigned long>(b.ageS / 60)) : "--", right, y + 25, k_.grey, 2);
      } else {
        if (red) glow(g, k_.tag, view::lookLabel(lookOf(b), b.alerts), x + nw + 8, y + 8, k_.card, true, 0);
        sign(g, b, f13(), right - 16, y + 5, 16, 24, k_.card);
        const view::Readout t = view::readout(b.reading, true, m.unit, false);
        glow(g, k_.tag, fmt("%.0f W", std::fabs(b.reading.power_w)), right, y + 60, k_.card, red, 2);  // first: its halo is a box
        text(g, k_.tag, t.volts + "V", right, y + 43, k_.text, 2);
      }
      neonBar(g, x, y + 82, kW - 14, 8, part(b), state(b), k_.card);
    }
  }

  void drawSingle(lgfx::LovyanGFX& g, const Model& m, const BatteryView& b) const override {
    const bool down = linkDown(b), red = lookOf(b) == view::Look::Alert;
    charge(g, b, f70(), f24(), 8, 23, 52, 88, 38, 58, k_.bg);
    constexpr int sx = 268;  // the column right of the charge
    if (!down && !estimate(b, false).empty()) glow(g, k_.small, estimate(b, false), sx, 98, k_.bg, red, 1);  // first: its halo is a box
    sign(g, b, f24(), sx - 18, 22, 36, 48, k_.bg);
    if (down) glow(g, k_.tag, view::lookLabel(lookOf(b), b.alerts), sx, 82, k_.bg, true, 1);
    else if (red) text(g, k_.tag, view::lookLabel(lookOf(b), b.alerts), sx, 82, k_.red, 1);  // no halo over the time below
    else if (estimate(b, false).empty()) text(g, k_.tag, view::stateWord(lookOf(b), b.alerts), sx, 82, k_.text, 1);
    else text(g, k_.tag, estimate(b, true), sx, 82, k_.label, 1);
    if (down) text(g, k_.tag, age(b), sx, 99, k_.label, 1);
    neonBar(g, 8, 124, 304, 11, part(b), state(b), k_.bg);

    // Volts, amps, watts and temperature on small tubes; fewer decimals for a large number, so all four fit.
    constexpr int kW = 17, kH = 38;
    const BatteryReading& r = b.reading;
    const view::Readout t = view::readout(r, b.hasReading, m.unit, b.alerts.isActive(AlertKind::TempHigh));
    const std::string v[] = {b.hasReading ? t.volts : "88", !b.hasReading ? "88" : std::fabs(r.current_a) < 10 ? t.amps : fmt("%+.1f", r.current_a),
                             !b.hasReading ? "88" : std::fabs(r.power_w) < 100 ? t.watts : fmt("%.0f", std::fabs(r.power_w)),
                             b.hasReading ? t.temp : "88"};
    const std::string label[] = {"VOLTS", "AMPS", "WATTS", std::string("\xC2\xB0") + view::unitLetter(m.unit)};
    const auto width = [](const std::string& s) {
      int w = -kKit.gap;
      for (char c : s) w += c == '.' ? kKit.point : kW + kKit.gap;
      return w;
    };
    int sum = 0;
    for (const std::string& s : v) sum += width(s);
    const int gap = std::max(3, (304 - sum) / 3);
    int x = 8;
    for (int i = 0; i < 4; i++) {
      int tx = x;
      for (char c : v[i]) {
        if (c == '.') {
          neonPoint(g, kKit, tx - 1, 147 + kH - 22, 22, !down);
          tx += kKit.point;
          continue;
        }
        tube(g, kKit, c == '+' || c == '-' ? f17() : f26(), tx, 147, kW, kH, c, !down, i == 3 && b.alerts.isActive(AlertKind::TempHigh), k_.bg);
        tx += kW + kKit.gap;
      }
      board(g, x, 147 + kH, width(v[i]));
      text(g, k_.tag, label[i], x + width(v[i]) / 2, 191, k_.label, 1);
      x += width(v[i]) + gap;
    }
    text(g, k_.tag, fit(g, k_.tag, b.entry.name, 120), 8, 207, k_.label);
    if (b.hasReading) text(g, k_.tag, fmt("%.1f / %.1f Ah", r.remaining_ah, r.full_ah), 312, 207, k_.label, 2);
  }
};

}  // namespace

const ThemeRenderer& nixieRenderer() {
  static const NixieRenderer r;
  return r;
}

}  // namespace bms::ui::retro
