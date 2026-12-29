// Meter on the Core2: old needle instruments lit by a bulb, counter drums and lamps.
#include <M5Unified.h>
#include <algorithm>
#include <cmath>
#include "core/Color565.h"
#include "ui/Retro.h"
#include "ui/SmoothFont.h"
#include "ui/fonts/barlow_condensed_13.h"
#include "ui/fonts/barlow_condensed_17.h"
#include "ui/fonts/barlow_condensed_24.h"
#include "ui/fonts/barlow_condensed_30.h"
#include "ui/retro/MeterFace.h"

namespace bms::ui::retro {

namespace {

const lgfx::IFont* f13() { static SmoothFont f("Barlow13", kBarlowCondensed13, sizeof kBarlowCondensed13); return f.get(); }
const lgfx::IFont* f17() { static SmoothFont f("Barlow17", kBarlowCondensed17, sizeof kBarlowCondensed17); return f.get(); }
const lgfx::IFont* f24() { static SmoothFont f("Barlow24", kBarlowCondensed24, sizeof kBarlowCondensed24); return f.get(); }
const lgfx::IFont* f30() { static SmoothFont f("Barlow30", kBarlowCondensed30, sizeof kBarlowCondensed30); return f.get(); }

const Look& look() {
  static const Look k{0x18A2, 0x2903, 0x39A5, 0xEF19, 0xA4B0, 0xE547, 0x3D69, 0xED04, 0xE227, 0x7B8C, 0x49E6,
                      {f13(), 13, 9}, {f17(), 17, 12}, {f24(), 24, 17}, false};
  return k;
}

const setup::Style& setupStyle() {
  static const setup::Font kBig[] = {{f30(), 1.0f, 0, false, 9, 21}, {f24(), 1.0f, 0, false, 7, 17}};
  static const setup::Style s{nullptr, {f13(), 1.0f, 0, false, 4, 9}, {f17(), 1.0f, 0, false, 5, 12},
                              kBig, 2, 0xE547, 0xA4B0, 0xEF19, true, nullptr};
  return s;
}

constexpr int kRim = 3, kPivotUp = 9;
constexpr float kHalf = 57.0f * 3.14159265f / 180.0f;  // the scale runs this far to each side of upright
float scaleAngle(float part) { return (std::max(0.0f, std::min(1.0f, part)) * 2 - 1) * kHalf; }

class MeterRenderer final : public RetroRenderer {
 public:
  MeterRenderer() : RetroRenderer(look(), setupStyle()) {}

 private:
  const Face number_{f30(), 30, 21};

  void cellBar(lgfx::LovyanGFX& g, const BatteryView&, int x, int mid, int w, float part, int state) const override {
    if (w >= 60) return glassBulbs(g, x, mid, w, part, state, k_.bg, 14);
    g.fillRect(x, mid - 3, w, 6, k_.track);
    if (state) g.fillRect(x, mid - 3, std::max(2, static_cast<int>(part * w)), 6, state == 2 ? k_.red : k_.accent);
  }

  static void face(lgfx::LovyanGFX& g, int x, int y, int w, int h, bool dull) {
    g.fillSmoothRoundRect(x, y, w, h, 6, kFrame);
    g.fillSmoothRoundRect(x + kRim, y + kRim, w - 2 * kRim, h - 2 * kRim, 4, dull ? kDull : kCream);
  }
  static void light(lgfx::LovyanGFX& g, int x, int y, int w, int h, bool dull) {
    if (&g == static_cast<lgfx::LovyanGFX*>(&M5.Display)) return;  // drawn straight to the panel: no picture to light
    lightFace(static_cast<M5Canvas&>(g), x + kRim, y + kRim, w - 2 * kRim, h - 2 * kRim, dull);
  }
  static void tick(lgfx::LovyanGFX& g, int cx, int cy, float a, int r0, int r1, float half) {
    g.drawWideLine(cx + sinf(a) * r0, cy - cosf(a) * r0, cx + sinf(a) * r1, cy - cosf(a) * r1, half, kInk);
  }
  static void needle(lgfx::LovyanGFX& g, int cx, int cy, int len, int hub, float a) {
    g.drawWedgeLine(cx, cy, cx + sinf(a) * len, cy - cosf(a) * len, 1.6f, 0.7f, kNeedle);
    g.setClipRect(cx - hub - 2, cy - hub - 2, 2 * hub + 4, hub + 2 + kPivotUp - kRim);
    g.fillSmoothCircle(cx, cy, hub, kHub);
    g.fillSmoothCircle(cx, cy - hub / 4, 1, kInkSoft);
    g.clearClipRect();
  }

  static int radius(int w, int h) { return std::min(h - kPivotUp - kRim - 15, static_cast<int>((w / 2 - kRim - 4) / 0.84f) - 7); }

  // The scale 0-100 % with the red zone up to the "charge below" limit; labels every `step` %.
  void scale(lgfx::LovyanGFX& g, const BatteryView& b, const Model& m, int x, int y, int w, int h, int step) const {
    const bool down = linkDown(b);
    face(g, x, y, w, h, down);
    const int cx = x + w / 2, cy = y + h - kPivotUp, r = radius(w, h);
    const uint16_t paper = down ? kDull : kCream;
    faceArc(g, cx, cy, r + 4, r + 6, -kHalf - 0.03f, kHalf + 0.03f, kArc, paper);
    const int low = m.settings ? m.settings->alerts.soc_low_pct : AlertLimits{}.soc_low_pct;
    if (low > 0) faceArc(g, cx, cy, r - 8, r - 3, -kHalf, scaleAngle(low / 100.0f), kNeedle, paper);
    for (int p = 0; p <= 100; p += 5) tick(g, cx, cy, scaleAngle(p / 100.0f), r - (p % 10 == 0 ? 10 : 6), r, p % 10 == 0 ? 0.8f : 0.5f);
    for (int p = 0; p <= 100; p += step) {
      const float a = scaleAngle(p / 100.0f);
      const int at = r - 19;
      text(g, k_.tag, std::to_string(p), cx + lroundf(sinf(a) * at), cy - lroundf(cosf(a) * at) - 4, kInk, 1);
    }
  }
  // Lights the printed face, then puts the needle and the lamp in front of it.
  void finish(lgfx::LovyanGFX& g, const BatteryView& b, int x, int y, int w, int h) const {
    const bool down = linkDown(b);
    light(g, x, y, w, h, down);
    needle(g, x + w / 2, y + h - kPivotUp, radius(w, h) - 1, std::max(9, h / 9), scaleAngle(down ? 0 : b.reading.soc_pct / 100.0f));
    const uint16_t col = colour(b);
    g.fillSmoothCircle(x + 13, y + 13, 6, kFrame);
    g.fillSmoothCircle(x + 13, y + 13, 5, down ? kLampOff : col);
    g.fillSmoothCircle(x + 11, y + 11, 1, blend565(down ? kLampOff : col, 0xFFFF, 150));
  }

  // A number on counter drums; align 0 from x, 1 centred on it, 2 ending there. Returns the width.
  int drums(lgfx::LovyanGFX& g, const Face& f, const std::string& s, int x, int y, int bw, int bh, bool dim, int align) const {
    constexpr int kDot = 6;
    int w = -1;
    for (char c : s) w += (c == '.' ? kDot : bw) + 1;
    x -= align == 1 ? w / 2 : align == 2 ? w : 0;
    for (char c : s) {
      const int cw = c == '.' ? kDot : bw;
      if (c != '.') {
        g.fillRect(x, y, bw, bh, kFrame);
        g.drawFastHLine(x, y, bw, k_.track);
        g.drawFastHLine(x, y + bh - 1, bw, k_.track);
      }
      text(g, f, std::string(1, c), x + cw / 2, y + (bh - f.cap) / 2, dim ? k_.grey : k_.text, 1);
      x += cw + 1;
    }
    return w;
  }

  void drawPair(lgfx::LovyanGFX& g, const Model& m) const override {
    constexpr int kW = 155, kH = 108, y0 = 22;
    for (int i = 0; i < 2; i++) {
      const BatteryView& b = m.batteries[i];
      const bool down = linkDown(b);
      const int x = 3 + i * 159, right = x + kW;
      scale(g, b, m, x, y0, kW, kH, 20);
      const int cx = x + kW / 2;
      const view::Look l = lookOf(b);
      const bool bad = down || l == view::Look::Alert;
      text(g, k_.tag, bad ? view::lookLabel(l, b.alerts) : "% CHARGE", cx, y0 + 62, bad ? kNeedle : kInkSoft, 1);
      text(g, k_.tag, fit(g, k_.tag, b.entry.name, 50), right - 8, y0 + 9, kInk, 2);
      if (!down) text(g, k_.small, fmt("%d%%", b.reading.soc_pct), right - 8, y0 + kH - 20, kInk, 2);
      finish(g, b, x, y0, kW, kH);

      text(g, k_.small, down ? age(b) : view::stateWord(l, b.alerts), x + 2, 137, k_.text);
      const std::string time = estimate(b, false);
      if (!time.empty()) text(g, k_.tag, (estimate(b, true) == "LEFT" ? "LEFT " : "FULL ") + time, right - 2, 140, k_.label, 2);
      const view::Readout t = view::readout(b.reading, b.hasReading, m.unit, false);
      const int w = drums(g, k_.medium, t.volts, x + 2, 156, 16, 25, down, 0);
      text(g, k_.small, "V", x + w + 6, 165, k_.label);
      text(g, k_.medium, t.amps + "A", right - 2, 160, down ? k_.grey : k_.text, 2);
      text(g, k_.small, t.watts + " W", x + 2, 188, k_.label);
      text(g, k_.small, t.temp + "\xC2\xB0" + view::unitLetter(m.unit), right - 2, 188, k_.label, 2);
      if (b.hasReading && b.reading.cell_count > 0)
        text(g, k_.tag, fmt("CELLS %.3f - %.3f V", b.reading.cellMinMv() / 1000.0f, b.reading.cellMaxMv() / 1000.0f), x + 2, 207,
             !down && b.alerts.isActive(AlertKind::CellSpread) ? k_.red : k_.label);
    }
  }

  void drawFour(lgfx::LovyanGFX& g, const Model& m) const override {
    constexpr int kW = 155, kH = 97;
    const int n = std::min<int>(m.batteries.size(), kMaxBatteries);
    for (int i = 0; i < kMaxBatteries; i++) {
      const int x = 3 + i % 2 * 159, y = 22 + i / 2 * 100, right = x + kW - 8;
      if (i >= n) {
        card(g, x, y, kW, kH);
        text(g, k_.small, "EMPTY SLOT", x + kW / 2, y + 42, k_.grey, 1);
        continue;
      }
      const BatteryView& b = m.batteries[i];
      const bool down = linkDown(b);
      const view::Look l = lookOf(b);
      scale(g, b, m, x, y, kW, kH, 50);
      text(g, k_.tag, fit(g, k_.tag, b.entry.name, 42), x + 22, y + 9, kInk);
      const view::Readout t = view::readout(b.reading, b.hasReading, m.unit, false);
      text(g, k_.tag, down ? "-- V" : t.volts + " V", right, y + 9, kInk, 2);
      if (down || l == view::Look::Alert) text(g, k_.tag, view::lookLabel(l, b.alerts), x + kW / 2, y + 56, kNeedle, 1);
      if (down) {
        text(g, k_.tag, age(b), right, y + kH - 17, kInkSoft, 2);
      } else {
        text(g, k_.tag, fmt("%d%%", b.reading.soc_pct), x + 9, y + kH - 17, kInk);
        text(g, k_.tag, fmt("%.0f W", std::fabs(b.reading.power_w)), right, y + kH - 17, kInk, 2);
      }
      finish(g, b, x, y, kW, kH);
    }
  }

  void drawSingle(lgfx::LovyanGFX& g, const Model& m, const BatteryView& b) const override {
    constexpr int kX = 3, kY = 22, kW = 314, kH = 122, kLow = 148, kLowH = 71, kPw = 102;
    const bool down = linkDown(b);
    const view::Look l = lookOf(b);
    const bool bad = down || l == view::Look::Alert;
    scale(g, b, m, kX, kY, kW, kH, 20);
    text(g, k_.tag, bad ? view::lookLabel(l, b.alerts) : "% CHARGE", kX + kW / 2, kY + 66, bad ? kNeedle : kInkSoft, 1);
    text(g, k_.small, fit(g, k_.small, b.entry.name, 78), kX + kW - 10, kY + 8, kInk, 2);
    text(g, k_.small, view::lookLabel(l, b.alerts), kX + 24, kY + 8, kInk);
    if (b.hasReading) text(g, k_.tag, fmt("%.1f / %.1f Ah", b.reading.remaining_ah, b.reading.full_ah), kX + 10, kY + kH - 34, kInkSoft);
    if (down) text(g, k_.tag, age(b), kX + 10, kY + kH - 19, kInkSoft);
    else if (!estimate(b, false).empty())
      text(g, k_.tag, (estimate(b, true) == "LEFT" ? "LEFT " : "FULL IN ") + estimate(b, false), kX + 10, kY + kH - 19, kInkSoft);
    if (!down) text(g, k_.medium, fmt("%d %%", b.reading.soc_pct), kX + kW - 10, kY + kH - 27, kInk, 2);
    finish(g, b, kX, kY, kW, kH);

    // Ammeter, zero in the middle: the smallest range that holds the current.
    const float amps = down ? 0 : b.reading.current_a;
    int range = 20;
    for (int next : {50, 100, 200, 500})
      if (std::fabs(amps) > range) range = next;
    face(g, kX, kLow, kPw, kLowH, down);
    const int cx = kX + kPw / 2, cy = kLow + kLowH - kPivotUp, r = 46;
    for (int i = 0; i <= 10; i++) tick(g, cx, cy, scaleAngle(i / 10.0f), r - (i % 5 == 0 ? 7 : 4), r, i % 5 == 0 ? 0.8f : 0.5f);
    for (int side : {-1, 1}) {
      const float a = side * kHalf * 0.9f;
      text(g, k_.tag, std::to_string(range), cx + lroundf(sinf(a) * (r - 15)), cy - lroundf(cosf(a) * (r - 15)) - 4, kInk, 1);
    }
    text(g, k_.tag, "DIS", kX + 7, kLow + kLowH - 15, kInkSoft);
    text(g, k_.tag, "CHG", kX + kPw - 7, kLow + kLowH - 15, kInkSoft, 2);
    light(g, kX, kLow, kPw, kLowH, down);
    needle(g, cx, cy, r - 1, 8, scaleAngle(0.5f + amps / (2.0f * range)));

    const view::Readout t = view::readout(b.reading, b.hasReading, m.unit, b.alerts.isActive(AlertKind::TempHigh));
    const int vx = kX + 106, wx = kX + 212;
    card(g, vx, kLow, kPw, kLowH);
    text(g, k_.tag, "VOLTS D.C.", vx + kPw / 2, kLow + 8, k_.label, 1);
    drums(g, number_, t.volts, vx + kPw / 2, kLow + 25, 20, 36, down, 1);
    card(g, wx, kLow, kPw, kLowH);
    text(g, k_.tag, "AMPS", wx + 7, kLow + 9, k_.label);
    text(g, k_.small, t.amps, wx + kPw - 7, kLow + 7, down ? k_.grey : k_.text, 2);
    text(g, k_.tag, "WATTS", wx + 7, kLow + 32, k_.label);
    text(g, k_.small, t.watts, wx + kPw - 7, kLow + 30, down ? k_.grey : k_.text, 2);
    text(g, k_.tag, "TEMP", wx + 7, kLow + 55, k_.label);
    text(g, k_.small, t.temp + "\xC2\xB0" + view::unitLetter(m.unit), wx + kPw - 7, kLow + 53, down ? k_.grey : k_.text, 2);
  }
};

}  // namespace

const ThemeRenderer& meterRenderer() {
  static const MeterRenderer r;
  return r;
}

}  // namespace bms::ui::retro
