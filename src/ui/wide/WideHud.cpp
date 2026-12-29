// HUD on the Tab5: ring gauges with ticks, corner brackets, Orbitron numbers and segmented bars.
#include <M5Unified.h>
#include <algorithm>
#include <cmath>
#include "core/Color565.h"
#include "core/TextFormat.h"
#include "ui/Chrome.h"
#include "ui/Ui.h"
#include "ui/wide/Style.h"
#include "ui/wide/WideUi.h"

namespace bms::ui::wide {

namespace {
constexpr int kMargin = 16;
constexpr float kPi = 3.14159265f;
constexpr float kStart = 0.75f * kPi, kSweep = 1.5f * kPi;  // 270 degrees, open at the bottom
}  // namespace

// The outline of a panel with bright corners in the battery's colour.
void WideUi::hudPanel(int x, int y, int w, int h, uint16_t col) {
  constexpr int kLen = 34, kThick = 4;
  gfx_->drawRect(x, y, w, h, skin_->edge);
  for (int i = 0; i < 4; i++) {
    const int cx = i % 2 ? x + w : x, cy = i / 2 ? y + h : y;
    gfx_->fillRect(i % 2 ? cx - kLen : cx, i / 2 ? cy - kThick : cy, kLen, kThick, col);
    gfx_->fillRect(i % 2 ? cx - kThick : cx, i / 2 ? cy - kLen : cy, kThick, kLen, col);
  }
}

// The gauge, r px to its outer edge, with ticks outside it to r + 18. Edges are blended: fillArc's are jagged.
void WideUi::gauge(int cx, int cy, int r, int thick, int socPct, uint16_t col) {
  const float inner = r - thick, lit = kSweep * std::max(0, std::min(100, socPct)) / 100.0f;
  for (int dy = -r - 1; dy <= r + 1; dy++) {
    for (int dx = -r - 1; dx <= r + 1; dx++) {
      const int d2 = dx * dx + dy * dy;
      if (d2 > (r + 1) * (r + 1) || d2 < (inner - 1) * (inner - 1)) continue;
      const float d = sqrtf(d2);
      float cover = std::min(1.0f, std::min(r - d, d - inner) + 0.5f);
      float a = atan2f(dy, dx) - kStart;
      if (a < 0) a += 2 * kPi;
      if (a > kStart + kPi) a -= 2 * kPi;  // just before the start
      cover = std::min(cover, std::min(a, kSweep - a) * d + 0.5f);
      if (cover <= 0) continue;
      const float on = std::max(0.0f, std::min(1.0f, (lit - a) * d + 0.5f));
      const uint16_t c = lit > 0 ? blend565(skin_->track, col, static_cast<int>(on * 255)) : skin_->track;
      gfx_->drawPixel(cx + dx, cy + dy, cover < 1 ? blend565(skin_->card, c, static_cast<int>(cover * 255)) : c);
    }
  }
  for (int k = 0; k <= 10; k++) {
    const float a = kSweep * k / 10, c = cosf(kStart + a), s = sinf(kStart + a);
    gfx_->drawWideLine(cx + lroundf(c * (r + 8)), cy + lroundf(s * (r + 8)), cx + lroundf(c * (r + 17)),
                       cy + lroundf(s * (r + 17)), 1.5f, lit > 0 && a <= lit + 0.001f ? col : skin_->track);
  }
}

// The gauge with the charge, SOC and the direction mark inside.
void WideUi::socGauge(const BatteryView& b, bool blinkOn, int cx, int cy, int r, int thick) {
  const uint16_t col = skin_->battery(b);
  gauge(cx, cy, r, thick, b.hasReading ? b.reading.soc_pct : 0, col);
  const std::string s = b.hasReading ? std::to_string(b.reading.soc_pct) : "--";
  const int w = textW(huge(), s), pw = b.hasReading ? 6 + textW(medium(), "%") : 0;
  const int x = cx - (w + pw) / 2, top = cy - huge().cap / 2 - 10;
  text(huge(), s, x, top, linkDown(b) ? skin_->grey : skin_->text);
  if (pw) text(medium(), "%", x + w + 6, top + huge().cap - medium().cap, col);
  text(tag(), "SOC", cx, top + huge().cap + 18, skin_->label, 1);
  directionMark(b, blinkOn, cx - 22, cy + r * 62 / 100, 44, 30);
}

// The state with its glyph, ending at `right`; returns the width.
int WideUi::hudState(const BatteryView& b, int right, int capTop) {
  const view::Look l = lookOf(b);
  const std::string s = view::stateWord(l, b.alerts);
  const uint16_t col = skin_->battery(b);
  const int x = right - textW(small(), s), cap = small().cap;
  text(small(), s, x, capTop, col);
  if (l == view::Look::Alert) return right - x + 22 + text(small(), "!", x - 22, capTop, col);
  if (l == view::Look::Charging || l == view::Look::Discharging)
    fillMark(*gfx_, l == view::Look::Charging, x - 20, capTop + 1, 20, cap - 2, col);
  else gfx_->fillRect(x - 28, capTop + 3, cap - 6, cap - 6, col);
  return right - x + 32;
}

void WideUi::hudInfo(const BatteryView& b, int x, int capTop, bool centred) {
  const std::string ah = b.hasReading && b.reading.full_ah > 0 ? fmt("%ldAh \xC2\xB7 ", lround(b.reading.full_ah)) : "";
  const std::string bt = b.rssi < 0 ? fmt("BT %ddBm", b.rssi) : "BT --";
  if (centred) x -= textW(small(), ah + bt) / 2;
  if (!ah.empty()) x += text(small(), ah, x, capTop, linkDown(b) ? skin_->grey : skin_->label);
  const view::Signal s = view::bleSignal(b.rssi);
  text(small(), bt, x, capTop, s == view::Signal::Good ? skin_->blue : skin_->level(s));
}

// A value behind a cyan rule, 54 rows; a number too wide for `room` takes the smaller font.
void WideUi::hudValue(const std::string& label, const std::string& num, const std::string& unit, uint16_t col, int x, int y,
                      int room) {
  gfx_->fillRect(x, y, 4, 54, skin_->accent);
  text(tag(), label, x + 16, y, skin_->label);
  const int uw = unit.empty() ? 0 : 6 + textW(small(), unit);
  const Font& f = 16 + textW(medium(), num) + uw <= room ? medium() : title();
  const int w = text(f, num, x + 16, y + 54 - f.cap, col);
  if (uw) text(small(), unit, x + 16 + w + 6, y + 54 - small().cap, skin_->label);
}

void WideUi::hudValues(const BatteryView& b, const Model& m, int x, int y, int pitch, int room) {
  static const char* const kLabels[] = {"VOLTAGE", "CURRENT", "POWER", "TEMP"};
  const bool hot = !linkDown(b) && b.alerts.isActive(AlertKind::TempHigh);
  const view::Readout r = view::readout(b.reading, b.hasReading, m.unit, hot);
  const std::string num[] = {r.volts, r.amps, r.watts, r.temp};
  const std::string unit[] = {"V", "A", "W", std::string("\xC2\xB0") + view::unitLetter(m.unit)};
  for (int i = 0; i < 4; i++)
    hudValue(kLabels[i], num[i], b.hasReading ? unit[i] : "", linkDown(b) ? skin_->grey : i == 3 && hot ? skin_->red : skin_->text,
             x, y + i * pitch, room);
}

// Time to full or left as a value; a battery without a link shows the age of its reading.
void WideUi::hudTime(const BatteryView& b, int x, int y, int room) {
  if (linkDown(b)) {
    gfx_->fillRect(x, y, 4, 54, skin_->grey);
    text(tag(), "LAST READING", x + 16, y, skin_->label);
    text(small(), b.hasReading ? chrome::upper(ageText(b.ageS)) : "NONE YET", x + 16, y + 54 - small().cap, skin_->grey);
    return;
  }
  const view::Estimate e = view::estimate(b.reading);
  const bool full = e.kind == view::Estimate::Kind::Full && e.minutes > 0;
  const char* label = full ? "TIME TO FULL" : e.kind == view::Estimate::Kind::Left ? "TIME LEFT" : "TIME";
  hudValue(label, view::clockText(e), "", skin_->text, x, y, room);
}

void WideUi::hudPairOfCards(const Model& m) {
  constexpr int kCardW = (kW - 3 * kMargin) / 2, kPad = 24, kR = 158;
  for (int i = 0; i < 2; i++) {
    const BatteryView& b = m.batteries[i];
    const int cx = kMargin + i * (kCardW + kMargin), x = cx + kPad, w = kCardW - 2 * kPad;
    hudPanel(cx, kTop, kCardW, kBottom - kTop, skin_->battery(b));
    addHit(cx, kTop, kCardW, kBottom - kTop, Action::OpenDetail, i);
    const int sw = hudState(b, x + w, kTop + 26);
    text(title(), fit(title(), b.entry.name, w - sw - 16), x, kTop + 23, skin_->text);
    hudInfo(b, x, kTop + 64, false);
    socGauge(b, m.blinkOn, x + kR + 18, kTop + 104 + kR + 18, kR, 22);
    const int vx = x + 2 * kR + 60;
    hudValues(b, m, vx, kTop + 100, 66, x + w - vx);
    hudTime(b, vx, kTop + 364, x + w - vx);
    gfx_->fillRect(x, kTop + 436, w, 1, skin_->edge);
    if (b.reading.cell_count <= 8 || !b.hasReading) cells(b, m, x, kTop + 450, w, 72, 2);
    stats(b, x, kTop + 526, w);
  }
}

void WideUi::hudGrid(const Model& m) {
  constexpr int kCardW = (kW - 3 * kMargin) / 2, kCardH = (kBottom - kTop - kMargin) / 2, kPad = 24;
  const int n = std::min<int>(m.batteries.size(), kMaxBatteries);
  for (int i = 0; i < kMaxBatteries; i++) {
    const int cx = kMargin + i % 2 * (kCardW + kMargin), cy = kTop + i / 2 * (kCardH + kMargin);
    const int x = cx + kPad, w = kCardW - 2 * kPad;
    if (i >= n) {
      chrome::dashedRect(*gfx_, cx, cy, kCardW, kCardH, skin_->grey);
      text(small(), "EMPTY SLOT \xC2\xB7 TAP TO PAIR", cx + kCardW / 2, cy + kCardH / 2 - 9, skin_->label, 1);
      addHit(cx, cy, kCardW, kCardH, Action::OpenPair);
      continue;
    }
    const BatteryView& b = m.batteries[i];
    const uint16_t col = skin_->battery(b);
    hudPanel(cx, cy, kCardW, kCardH, col);
    addHit(cx, cy, kCardW, kCardH, Action::OpenDetail, i);
    const int sw = hudState(b, x + w, cy + 26);
    text(title(), fit(title(), b.entry.name, w - sw - 16), x, cy + 23, skin_->text);
    soc(b, m.blinkOn, x, cy + 86, true);
    const view::Readout r = view::readout(b.reading, b.hasReading, m.unit, false);
    const uint16_t vc = linkDown(b) ? skin_->grey : skin_->text;
    hudValue("VOLTAGE", r.volts, b.hasReading ? "V" : "", vc, x + 400, cy + 68, w - 400);
    hudValue("CURRENT", r.amps, b.hasReading ? "A" : "", vc, x + 400, cy + 132, w - 400);
    chrome::segBar(*gfx_, x, cy + 200, w, 20, 24, b.hasReading ? view::litSegments(b.reading.soc_pct, 24) : 0, col,
                   skin_->track, 4);
    std::string line = b.hasReading ? chrome::upper(ageText(b.ageS)) : "NO READING YET";
    if (!linkDown(b))
      line = r.watts + "W \xC2\xB7 " + r.temp + "\xC2\xB0" + view::unitLetter(m.unit) + " \xC2\xB7 " +
             view::estimateShort(view::estimate(b.reading));
    text(small(), line, cx + kCardW / 2, cy + 236, linkDown(b) ? skin_->grey : skin_->label, 1);
  }
}

// The left panel of a battery's own screen.
void WideUi::hudGaugePanel(const BatteryView& b, const Model& m, int x, int y, int w, int h) {
  constexpr int kR = 172, kPad = 24;
  hudPanel(x, y, w, h, skin_->battery(b));
  const int cx = x + kPad + kR + 18;
  socGauge(b, m.blinkOn, cx, y + 24 + kR + 18, kR, 24);
  const std::string name = fit(medium(), b.entry.name, 2 * kR + 30);
  text(medium(), name, cx, y + 380, skin_->text, 1);
  hudInfo(b, cx, y + 424, true);
  const int vx = cx + kR + 40;
  hudValues(b, m, vx, y + 34, 84, x + w - 16 - vx);
  hudTime(b, vx, y + 370, x + w - 16 - vx);
  chrome::segBar(*gfx_, x + kPad, y + h - 62, w - 2 * kPad, 26, 30,
                 b.hasReading ? view::litSegments(b.reading.soc_pct, 30) : 0, skin_->battery(b), skin_->track, 5);
}

}  // namespace bms::ui::wide
