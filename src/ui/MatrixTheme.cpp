// Matrix on the Core2: 5x7 LED dots. A battery's colour is what it does: green charging or idle, amber discharging,
// red with an alert.
#include <algorithm>
#include <cmath>
#include "ui/Retro.h"
#include "ui/retro/Dots.h"

namespace bms::ui::retro {

namespace {

const Look& look() {
  static const DotFont two(2), three(3);
  static const Look k{0x0020, 0x0841, 0x2965, 0x4FEE, 0x3D2B, 0x4FEE, 0x4FEE, 0xFD84, 0xF9C6, 0x4AC9, 0x1903,
                      {&two, 13, 13}, {&two, 13, 13}, {&three, 20, 20}, true};
  return k;
}

const setup::Style& setupStyle() {
  static const DotFont two(2), three(3);
  static const setup::Font kBig[] = {{&three, 1.0f, 0, false, 0, 20}, {&two, 1.0f, 0, false, 0, 13}};
  static const setup::Style s{nullptr, {&fonts::Font0, 1.0f, 1, false, 0, 7}, {&fonts::AsciiFont8x16, 1.0f, 0, false, 2, 10},
                              kBig, 2, 0x4FEE, 0x3D2B, 0x4FEE, true, nullptr};
  return s;
}

class MatrixRenderer final : public RetroRenderer {
 public:
  MatrixRenderer() : RetroRenderer(look(), setupStyle()) {}

 private:
  bool rows() const override { return true; }

  void cellBar(lgfx::LovyanGFX& g, const BatteryView& b, int x, int mid, int w, float part, int state) const override {
    ledBar(g, x, mid - 5, w, 10, std::max(3, w / 9), state ? part : 0, state == 2 ? k_.red : colour(b), k_.track);
  }

  // Three digits and % on panels of LEDs `pitch` apart; returns the width.
  int charge(lgfx::LovyanGFX& g, const BatteryView& b, int x, int y, int pitch, int pad, int gap) const {
    const std::string s = linkDown(b) ? " -- " : fmt("%3d%%", b.reading.soc_pct);
    const int w = 5 * pitch + 2 * pad;
    for (int i = 0; i < 4; i++) ledPanel(g, s[i], x + i * (w + gap), y, pitch, pad, colour(b), k_.track);
    return 4 * w + 3 * gap;
  }

  static std::string packed(std::string s) {  // "3h 06m" -> "3h06m"
    s.erase(std::remove(s.begin(), s.end(), ' '), s.end());
    return s;
  }

  void drawPair(lgfx::LovyanGFX& g, const Model& m) const override {
    for (int i = 0; i < 2; i++) {
      const BatteryView& b = m.batteries[i];
      const bool down = linkDown(b);
      const uint16_t col = colour(b);
      const int cx = 3 + i * 159, x = cx + 7, right = x + 141;
      card(g, cx, 22, 155, 196);
      const view::Look l = lookOf(b);
      const std::string state = down ? "" : view::lookLabel(l, b.alerts);
      const int sw = text(g, k_.small, state, right, 29, col, 2);
      text(g, k_.small, fit(g, k_.small, b.entry.name, 141 - sw - 6), x, 29, k_.label);
      charge(g, b, x + 2, 48, 6, 1, 3);
      ledBar(g, x, 98, 141, 9, 16, down ? 0 : b.reading.soc_pct / 100.0f, col, k_.track);
      const view::Readout t = view::readout(b.reading, b.hasReading, m.unit, false);
      text(g, k_.small, t.volts + "V", x, 116, col);
      text(g, k_.small, t.amps + "A", x, 136, col);
      text(g, k_.small, t.watts + "W", x, 156, col);
      text(g, k_.small, t.temp + "\xC2\xB0" + view::unitLetter(m.unit), right, 156, col, 2);
      if (down) {
        text(g, k_.small, view::lookLabel(l, b.alerts), x, 178, k_.red);
        text(g, k_.small, age(b), x, 198, k_.label);
        continue;
      }
      const std::string time = estimate(b, false);
      if (!time.empty()) text(g, k_.small, (estimate(b, true) == "LEFT" ? "LEFT " : "FULL ") + packed(time), x, 178, k_.label);
      if (b.reading.cell_count > 0) text(g, k_.small, fmt("DIFF %umV", b.reading.cellSpreadMv()), x, 198, k_.label);
    }
  }

  void drawFour(lgfx::LovyanGFX& g, const Model& m) const override {
    const int n = std::min<int>(m.batteries.size(), kMaxBatteries);
    for (int i = 0; i < kMaxBatteries; i++) {
      const int y = 22 + 50 * i;
      if (i > 0) g.drawFastHLine(4, y - 1, 312, k_.edge);
      if (i >= n) {
        text(g, k_.small, "EMPTY SLOT", 160, y + 18, k_.grey, 1);
        continue;
      }
      const BatteryView& b = m.batteries[i];
      const bool down = linkDown(b);
      const uint16_t col = colour(b);
      text(g, k_.small, fit(g, k_.small, b.entry.name, 90), 4, y + 7, col);
      if (down) {
        text(g, k_.medium, view::lookLabel(lookOf(b), b.alerts), 104, y + 4, k_.red);
        text(g, k_.small, age(b), 104, y + 30, k_.label);
        continue;
      }
      text(g, k_.medium, fmt("%3d%%", b.reading.soc_pct), 94, y + 4, col);
      ledBar(g, 170, y + 5, 66, 18, 8, b.reading.soc_pct / 100.0f, col, k_.track);
      const std::string p = fmt("%+.0fW", std::fabs(b.reading.power_w) < 0.5f ? 0.0f : b.reading.power_w);
      if (p.size() <= 4) text(g, k_.medium, p, 316, y + 4, col, 2);
      else text(g, k_.small, p, 316, y + 7, col, 2);
      const view::Readout t = view::readout(b.reading, true, m.unit, false);
      text(g, k_.small, t.volts + "V", 4, y + 30, col);
      text(g, k_.small, t.temp + "\xC2\xB0" + view::unitLetter(m.unit), 90, y + 30, col);
      text(g, k_.small, view::lookLabel(lookOf(b), b.alerts), 158, y + 30, col);
      text(g, k_.small, packed(estimate(b, false)), 316, y + 30, k_.label, 2);
    }
  }

  void drawSingle(lgfx::LovyanGFX& g, const Model& m, const BatteryView& b) const override {
    const bool down = linkDown(b);
    const uint16_t col = colour(b);
    charge(g, b, 6, 25, 8, 3, 4);  // 196 x 62
    text(g, k_.small, fit(g, k_.small, b.entry.name, 104), 212, 27, k_.label);
    if (down) {
      const std::string a = age(b);  // on two lines: "12 MIN" / "AGO"
      const size_t cut = a.rfind(' ');
      text(g, k_.small, fit(g, k_.small, a.substr(0, cut), 106), 212, 50, k_.label);
      if (cut != std::string::npos) text(g, k_.small, a.substr(cut + 1), 212, 70, k_.label);
    } else {
      text(g, k_.small, estimate(b, true), 212, 47, k_.label);
      text(g, k_.medium, packed(estimate(b, false)), 212, 66, col);
    }
    ledBar(g, 6, 94, 308, 13, 30, down ? 0 : b.reading.soc_pct / 100.0f, col, k_.track);
    const view::Readout t = view::readout(b.reading, b.hasReading, m.unit, b.alerts.isActive(AlertKind::TempHigh));
    const struct {
      const char* label;
      std::string value;
    } v[] = {{"VOLT", t.volts + "V"}, {"AMPS", t.amps + "A"}, {"WATT", t.watts + "W"},
             {"TEMP", t.temp + "\xC2\xB0" + view::unitLetter(m.unit)}};
    for (int i = 0; i < 4; i++) {
      const int x = 6 + i % 2 * 160, y = 118 + i / 2 * 52;
      text(g, k_.small, v[i].label, x, y, k_.label);
      text(g, k_.medium, v[i].value, x, y + 19, col);
    }
  }
};

}  // namespace

const ThemeRenderer& matrixRenderer() {
  static const MatrixRenderer r;
  return r;
}

}  // namespace bms::ui::retro
