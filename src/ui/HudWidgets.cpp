// Text, number and battery widgets shared by the HUD views (HudViews.cpp).
#include <algorithm>
#include <cmath>
#include <string>
#include "core/TextFormat.h"
#include "ui/Hud.h"

namespace bms::ui::hud {

namespace {

// A % sign `h` px tall standing on row `bottom`, with square rings like Orbitron's; returns its width.
int percent(lgfx::LovyanGFX& g, int x, int bottom, int h, uint16_t col) {
  const int w = (h * 3 + 2) / 4;
  const int t = h >= 16 ? 2 : 1;  // ring stroke; the diagonal is always 2 px
  const int b = std::max(2 * t + 2, (h * 2 + 2) / 5);
  const int top = bottom - h + 1;
  for (int k = 0; k < t; k++) {
    g.drawRect(x + k, top + k, b - 2 * k, b - 2 * k, col);
    g.drawRect(x + w - b + k, bottom - b + 1 + k, b - 2 * k, b - 2 * k, col);
  }
  for (int k = 0; k < 2; k++) g.drawLine(x + k, bottom, x + w - 2 + k, top, col);
  return w;
}

// The SOC string and the widths of its parts in one style.
struct Soc {
  std::string s;
  int numW, gap, pctH, pctW;
  int w() const { return numW + gap + pctW; }
};

Soc socParts(lgfx::LovyanGFX& g, const NumStyle& st, const BatteryView& b) {
  const bool known = b.hasReading;
  Soc p;
  p.s = known ? std::to_string(b.reading.soc_pct) : "--";
  p.numW = numW(g, st.font, st.size, p.s);
  p.pctH = st.digitH / 2;
  p.pctW = known ? (p.pctH * 3 + 2) / 4 : 0;
  p.gap = known ? std::max(1, st.digitH / 12) : 0;
  return p;
}

// Glyph and state label right-aligned at `right`.
void stateTag(lgfx::LovyanGFX& g, view::Look l, const AlertState& a, uint16_t col, int right, int top, int extra) {
  const std::string t = view::lookLabel(l, a);
  const int w = textW(g, kSmall, t, extra);
  text(g, kSmall, t, right - w, top, col, extra);
  glyph(g, l, right - w - 13, top + 7, col);
}

int stateTagW(lgfx::LovyanGFX& g, view::Look l, const AlertState& a, int extra) {
  return textW(g, kSmall, view::lookLabel(l, a), extra) + 13;
}

}  // namespace

uint16_t batteryColor(const BatteryView& b) { return signalColor(view::socLevel(lookOf(b), b.reading.soc_pct)); }

int textW(lgfx::LovyanGFX& g, const lgfx::IFont* f, const std::string& s, int extra) {
  g.setFont(f);
  g.setTextSize(1);
  return spacedWidth(g, s.c_str(), extra);
}

int text(lgfx::LovyanGFX& g, const lgfx::IFont* f, const std::string& s, int x, int top, uint16_t col, int extra) {
  g.setFont(f);
  g.setTextSize(1);
  g.setTextColor(col);
  return spaced(g, s.c_str(), x, top, extra);  // sets the top-left datum
}

std::string fitText(lgfx::LovyanGFX& g, const lgfx::IFont* f, const std::string& s, int maxW, int extra) {
  return bms::fitText(s, maxW, [&](const std::string& t) { return textW(g, f, t, extra); });
}

int numW(lgfx::LovyanGFX& g, const lgfx::IFont* f, float size, const std::string& s) {
  g.setFont(f);
  g.setTextSize(size);
  const int w = g.textWidth(s.c_str());
  g.setTextSize(1);
  return w;
}

int num(lgfx::LovyanGFX& g, const lgfx::IFont* f, float size, const std::string& s, int x, int baseline, uint16_t col) {
  g.setFont(f);
  g.setTextSize(size);
  g.setTextColor(col);
  g.setTextDatum(baseline_left);
  for (int k = 0; k < 4; k++) g.drawString(s.c_str(), x + k % 2, baseline - 1 + k / 2);
  const int w = g.textWidth(s.c_str());
  g.setTextSize(1);
  return w;
}

void sepDot(lgfx::LovyanGFX& g, int x, int yMid, uint16_t col, int w) {
  g.fillRect(x + w / 2 - 1, yMid - 1, 2, 2, col);
}

int socW(lgfx::LovyanGFX& g, const NumStyle& st, const BatteryView& b) { return socParts(g, st, b).w(); }

int socAt(lgfx::LovyanGFX& g, const NumStyle& st, const BatteryView& b, int x, int baseline, uint16_t numCol,
          uint16_t pctCol) {
  const Soc p = socParts(g, st, b);
  num(g, st.font, st.size, p.s, x, baseline, numCol);
  if (p.pctW > 0) percent(g, x + p.numW + p.gap, baseline - 1, p.pctH, pctCol);
  return p.w();
}

void socInGauge(lgfx::LovyanGFX& g, int cx, int cy, int dy, int fit, const NumStyle* styles, int count,
                const BatteryView& b, uint16_t numCol, uint16_t pctCol) {
  for (int i = 0; i < count; i++) {
    const NumStyle& st = styles[i];
    const int w = socW(g, st, b);
    const float corner = std::hypot(w / 2.0f, st.digitH / 2.0f + std::abs(dy));
    if (i + 1 < count && corner > fit) continue;
    socAt(g, st, b, cx - w / 2, cy + dy + st.digitH / 2, numCol, pctCol);
    return;
  }
}

void directionMark(lgfx::LovyanGFX& g, const BatteryView& b, bool blinkOn, int cx, int top, int w, int h) {
  const view::Mark mark = markOf(b);
  if (view::markShown(mark, blinkOn)) fillMark(g, mark == view::Mark::Up, cx, top, w, h, batteryColor(b));
}

// Letter spacing drops before the name is cut.
void titleRow(lgfx::LovyanGFX& g, const BatteryView& b, view::Look l, int left, int right, int top) {
  constexpr int kGap = 6;
  const int avail = right - left;
  for (int nameX = 1; nameX >= 0; nameX--)
    for (int tagX = 1; tagX >= 0; tagX--)
      if (textW(g, kSmall, b.entry.name, nameX) + kGap + stateTagW(g, l, b.alerts, tagX) <= avail) {
        text(g, kSmall, b.entry.name, left, top, kText, nameX);
        stateTag(g, l, b.alerts, batteryColor(b), right, top, tagX);
        return;
      }
  const int tagW = stateTagW(g, l, b.alerts, 0);
  text(g, kSmall, fitText(g, kSmall, b.entry.name, avail - kGap - tagW, 0), left, top, kText);
  stateTag(g, l, b.alerts, batteryColor(b), right, top, 0);
}

// The capacity is left out when unknown; the Bluetooth signal is in its band colour.
void infoLine(lgfx::LovyanGFX& g, const BatteryView& b, int x, int top, bool centred) {
  const bool hasAh = b.hasReading && b.reading.full_ah > 0;
  const std::string ah = hasAh ? fmt("%ldAh", std::lround(b.reading.full_ah)) : "";
  const std::string bt = b.rssi < 0 ? fmt("BT %ddBm", b.rssi) : "BT --";
  const int ahW = hasAh ? textW(g, kSmall, ah) + kSepW : 0;
  if (centred) x -= (ahW + textW(g, kSmall, bt)) / 2;
  if (hasAh) {
    const uint16_t col = linkDown(b) ? kGrey : kLabel;
    text(g, kSmall, ah, x, top, col);
    sepDot(g, x + ahW - kSepW, top + 7, col);
    x += ahW;
  }
  text(g, kSmall, bt, x, top, bleColor(view::bleSignal(b.rssi)));
}

std::array<Value, 4> valueRows(const BatteryView& b, TempUnit u) {
  const bool k = b.hasReading;
  const bool down = linkDown(b);
  const uint16_t col = down ? kGrey : kText;
  const bool hot = !down && b.alerts.isActive(AlertKind::TempHigh);  // the alert looks at all six sensors
  const view::Readout t = view::readout(b.reading, k, u, hot);
  return {{
      {t.volts, "V", false, col},
      {t.amps, "A", false, col},
      {t.watts, "W", false, col},
      {t.temp, k ? std::string(1, view::unitLetter(u)) : "", k, hot ? kRed : col},
  }};
}

int valueW(lgfx::LovyanGFX& g, const Value& v) {
  return textW(g, kSmall, v.num, 1) + 5 + (v.degree ? 7 : 0) + textW(g, kSmall, v.unit);
}

void drawValue(lgfx::LovyanGFX& g, const Value& v, int x, int top) {
  x += text(g, kSmall, v.num, x, top, v.col, 1) + 5;
  if (v.degree) {
    degree(g, x, top + 2, kLabel);
    x += 7;
  }
  text(g, kSmall, v.unit, x, top, kLabel);
}

}  // namespace bms::ui::hud
