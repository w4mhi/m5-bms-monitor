// Meter on the Tab5: old panel instruments. Cream needle dials, indicator lamps and drum-counter digits.
#include <M5Unified.h>
#include <algorithm>
#include <cmath>
#include "core/Color565.h"
#include "core/TextFormat.h"
#include "ui/Chrome.h"
#include "ui/Ui.h"
#include "ui/retro/MeterFace.h"
#include "ui/wide/Style.h"
#include "ui/wide/WideUi.h"

namespace bms::ui::wide {

namespace {

using namespace retro;  // the face's colours

constexpr int kMargin = 16;
constexpr int kLampW = 40;    // an indicator lamp with the gap to its label
constexpr int kRim = 7;       // the black frame around a face
constexpr int kPivotUp = 17;  // the needle's pivot above the lower edge of the instrument
constexpr float kDeg = 3.14159265f / 180.0f;
constexpr float kHalf = 57.0f * kDeg;  // the scale runs this far to each side of upright

float scaleAngle(float part) { return (std::max(0.0f, std::min(1.0f, part)) * 2 - 1) * kHalf; }

// Radius of the ticks' outer end on an instrument h px high.
int dialRadius(int h) { return h - kPivotUp - kRim - 32; }

std::string temperature(const BatteryView& b, TempUnit u) {
  const bool hot = !linkDown(b) && b.alerts.isActive(AlertKind::TempHigh);
  return view::readout(b.reading, b.hasReading, u, hot).temp + " \xC2\xB0" + view::unitLetter(u);
}

}  // namespace

// Letter-spaced text; align as in text().
int WideUi::spaced(const Font& f, const std::string& s, int x, int capTop, uint16_t col, int extra, int align) {
  gfx_->setFont(f.font);
  gfx_->setTextSize(1);
  gfx_->setTextColor(col);
  const int w = chrome::spacedWidth(*gfx_, s.c_str(), extra);
  chrome::spaced(*gfx_, s.c_str(), x - (align == 1 ? w / 2 : align == 2 ? w : 0), capTop - (f.base - f.cap), extra);
  return w;
}

uint16_t WideUi::meterFace(int x, int y, int w, int h, bool dull) {
  const uint16_t face = dull ? kDull : kCream;
  gfx_->fillSmoothRoundRect(x, y, w, h, 14, kFrame);
  gfx_->fillSmoothRoundRect(x + kRim, y + kRim, w - 2 * kRim, h - 2 * kRim, 8, face);
  return face;
}

void WideUi::meterTick(int cx, int cy, float a, int r0, int r1, float halfWidth) {
  gfx_->drawWideLine(cx + sinf(a) * r0, cy - cosf(a) * r0, cx + sinf(a) * r1, cy - cosf(a) * r1, halfWidth, kInk);
}

// The needle and the black hub over its pivot, cut off by the lower rim.
void WideUi::meterNeedle(int cx, int cy, int len, int hub, float a) {
  gfx_->drawWedgeLine(cx, cy, cx + sinf(a) * len, cy - cosf(a) * len, 3.0f, 1.2f, kNeedle);
  gfx_->setClipRect(cx - hub - 2, cy - hub - 2, 2 * hub + 4, hub + 2 + kPivotUp - kRim);
  gfx_->fillSmoothCircle(cx, cy, hub, kHub);
  gfx_->fillSmoothCircle(cx, cy - hub / 4, std::max(3, hub / 9), kInkSoft);
  gfx_->clearClipRect();
}

// The charge dial: 0-100 % with the low zone up to the "charge below" limit in red. `labels`: every how many %.
void WideUi::chargeDial(const BatteryView& b, const Model& m, int x, int y, int w, int h, int minor, int labels) {
  const bool down = linkDown(b);
  const uint16_t face = meterFace(x, y, w, h, down);
  const int cx = x + w / 2, cy = y + h - kPivotUp, r = dialRadius(h);
  const bool large = h > 260;
  retro::faceArc(*gfx_, cx, cy, r + 9, r + 15, -kHalf - 0.03f, kHalf + 0.03f, kArc, face);
  const int low = m.settings ? m.settings->alerts.soc_low_pct : AlertLimits{}.soc_low_pct;
  const int major = large ? 26 : 20;
  if (low > 0) retro::faceArc(*gfx_, cx, cy, r - major + 5, r - major + 15, -kHalf, scaleAngle(low / 100.0f), kNeedle, face);
  for (int p = 0; p <= 100; p += minor) {
    const bool big = p % 10 == 0;
    meterTick(cx, cy, scaleAngle(p / 100.0f), r - (big ? major : major * 6 / 10), r, big ? 1.5f : 1.0f);
  }
  const Font& f = h > 340 ? title() : small();
  for (int p = 0; p <= 100; p += labels) {
    const float a = scaleAngle(p / 100.0f);
    const int at = r - major - f.cap / 2 - 14;
    text(f, std::to_string(p), cx + lroundf(sinf(a) * at), cy - lroundf(cosf(a) * at) - f.cap / 2, kInk, 1);
  }

  const view::Look l = lookOf(b);
  const int ty = cy - r * (large ? 46 : 50) / 100;
  if (down || l == view::Look::Alert) spaced(small(), view::lookLabel(l, b.alerts), cx, ty, kNeedle, 3, 1);
  else spaced(small(), large ? "% CHARGE" : "%", cx, ty, large ? kInk : kInkSoft, 3, 1);
  if (large) {
    const std::string sub = down ? (b.hasReading ? chrome::upper(ageText(b.ageS)) : "NO READING")
                                 : fmt("%.1f / %.1f Ah", b.reading.remaining_ah, b.reading.full_ah);
    text(small(), sub, cx, ty + 36, kInkSoft, 1);
  }
}

// Lights the face once its print is complete, then adds the needle and the indicator lamp in front of it. Without a
// link the bulb is out and the needle rests at 0, as on an instrument with no signal.
void WideUi::finishDial(const BatteryView& b, int x, int y, int w, int h, int lampX, int lampMid) {
  const bool down = linkDown(b);
  if (canvas_) retro::lightFace(*canvas_, x + kRim, y + kRim, w - 2 * kRim, h - 2 * kRim, down);
  meterNeedle(x + w / 2, y + h - kPivotUp, dialRadius(h) - 2, h > 260 ? h / 8 : 28,
              scaleAngle(down ? 0 : b.reading.soc_pct / 100.0f));
  meterLamp(b, lampX, lampMid);
}

// The indicator lamp in the battery's colour; its label is printed at x + kLampW.
void WideUi::meterLamp(const BatteryView& b, int x, int mid) {
  constexpr int kR = 13;
  const uint16_t col = linkDown(b) ? kLampOff : skin_->battery(b);
  gfx_->fillSmoothCircle(x + kR, mid, kR + 3, kFrame);
  gfx_->fillSmoothCircle(x + kR, mid, kR, col);
  gfx_->fillSmoothCircle(x + kR - 4, mid - 4, 4, blend565(col, 0xFFFF, 130));
}

// A number on counter drums, digits bw x bh each, from x or (align 2) ending there; returns the width.
int WideUi::drums(const Font& f, const std::string& s, int x, int y, int bw, int bh, bool dim, int align) {
  constexpr int kGap = 3, kDotW = 14;
  int w = -kGap;
  for (char c : s) w += (c == '.' ? kDotW : bw) + kGap;
  if (align == 2) x -= w;
  for (char c : s) {
    const std::string one(1, c);
    if (c == '.') {
      text(f, one, x + kDotW / 2, y + (bh - f.cap) / 2, skin_->text, 1);
      x += kDotW + kGap;
      continue;
    }
    gfx_->fillRect(x, y, bw, bh, kFrame);
    gfx_->drawFastHLine(x, y, bw, skin_->track);
    gfx_->drawFastHLine(x, y + bh - 1, bw, skin_->track);
    text(f, one, x + bw / 2, y + (bh - f.cap) / 2, dim ? skin_->grey : skin_->text, 1);
    x += bw + kGap;
  }
  return w;
}

// The strip under the overviews: the power of the whole bank and how many batteries answer.
void WideUi::bankStrip(const Model& m, int h) {
  std::vector<float> powers;
  for (const BatteryView& b : m.batteries)
    if (!linkDown(b)) powers.push_back(b.reading.power_w);
  const int n = m.batteries.size(), on = powers.size(), y = kBottom - h;
  card(kMargin, y, kW - 2 * kMargin, h);
  const std::string s = "BANK " + view::netText(powers) + " \xC2\xB7 " +
                        (on == n ? fmt("%d UNITS", n) : fmt("%d OF %d ONLINE", on, n));
  spaced(small(), s, kW / 2, y + (h - small().cap) / 2, skin_->text, 3, 1);
}

void WideUi::meterPairOfCards(const Model& m) {
  constexpr int kCardW = (kW - 3 * kMargin) / 2, kFaceH = 322;
  for (int i = 0; i < 2; i++) {
    const BatteryView& b = m.batteries[i];
    const bool down = linkDown(b);
    const int x = kMargin + i * (kCardW + kMargin), right = x + kCardW;
    addHit(x, kTop, kCardW, kBottom - kTop, Action::OpenDetail, i);
    chargeDial(b, m, x, kTop, kCardW, kFaceH, 5, 20);
    text(small(), view::lookLabel(lookOf(b), b.alerts), x + 26 + kLampW, kTop + 27, kInk);
    text(small(), fit(small(), b.entry.name, 170), right - 26, kTop + 27, kInk, 2);
    if (!down) text(title(), fmt("%d %%", b.reading.soc_pct), right - 26, kTop + kFaceH - 50, kInk, 2);
    finishDial(b, x, kTop, kCardW, kFaceH, x + 26, kTop + 38);

    int y = kTop + kFaceH + 18;
    spaced(title(), view::stateWord(lookOf(b), b.alerts), x + 4, y, skin_->text, 2, 0);
    const view::Estimate e = view::estimate(b.reading);
    if (!down && (e.kind == view::Estimate::Kind::Full || e.kind == view::Estimate::Kind::Left))
      text(small(), chrome::upper(view::estimateText(e)), right - 4, y + 4, skin_->label, 2);
    y += 42;
    const view::Readout r = view::readout(b.reading, b.hasReading, m.unit, false);
    const int w = drums(medium(), r.volts, x + 4, y, 42, 62, down, 0);
    text(small(), "V", x + w + 14, y + 47 - small().cap, skin_->label);
    text(medium(), r.amps + " A", right - 4, y + 15, down ? skin_->grey : skin_->text, 2);
    y += 78;
    text(small(), r.watts + " W \xC2\xB7 " + temperature(b, m.unit), x + 4, y, skin_->label);
    if (b.hasReading && b.reading.cell_count > 0)
      text(small(), fmt("CELLS %.3f - %.3f V", b.reading.cellMinMv() / 1000.0f, b.reading.cellMaxMv() / 1000.0f), right - 4, y,
           !down && b.alerts.isActive(AlertKind::CellSpread) ? skin_->red : skin_->label, 2);
  }
  bankStrip(m, 52);
}

void WideUi::meterGrid(const Model& m) {
  constexpr int kStrip = 46, kGap = 12, kFaceW = (kW - 3 * kMargin) / 2, kFaceH = (kBottom - kTop - kStrip - 2 * kGap) / 2;
  const int n = std::min<int>(m.batteries.size(), kMaxBatteries);
  for (int i = 0; i < kMaxBatteries; i++) {
    const int x = kMargin + i % 2 * (kFaceW + kMargin), y = kTop + i / 2 * (kFaceH + kGap), right = x + kFaceW - 24;
    if (i >= n) {
      card(x, y, kFaceW, kFaceH);
      spaced(small(), "EMPTY SLOT \xC2\xB7 TAP TO PAIR", x + kFaceW / 2, y + kFaceH / 2 - 11, skin_->label, 2, 1);
      addHit(x, y, kFaceW, kFaceH, Action::OpenPair);
      continue;
    }
    const BatteryView& b = m.batteries[i];
    const bool down = linkDown(b);
    addHit(x, y, kFaceW, kFaceH, Action::OpenDetail, i);
    chargeDial(b, m, x, y, kFaceW, kFaceH, 5, 50);
    text(title(), fit(title(), b.entry.name, 170), x + 24 + kLampW, y + 25, kInk);
    const int low = y + kFaceH - kRim - 16 - title().cap;
    if (down) {
      text(title(), "-- V", right, y + 25, kInkSoft, 2);
      text(small(), b.hasReading ? chrome::upper(ageText(b.ageS)) : "NO READING", right, low + 4, kInkSoft, 2);
      finishDial(b, x, y, kFaceW, kFaceH, x + 24, y + 38);
      continue;
    }
    const view::Readout r = view::readout(b.reading, true, m.unit, false);
    text(title(), r.volts + " V", right, y + 25, kInk, 2);
    text(small(), fmt("%d %%", b.reading.soc_pct), right, y + 66, kInkSoft, 2);
    text(title(), r.amps + " A", x + 24, low, kInk);
    text(title(), r.watts + " W", right, low, kInk, 2);
    finishDial(b, x, y, kFaceW, kFaceH, x + 24, y + 38);
  }
  bankStrip(m, kStrip);
}

// The left side of a battery's own screen: the large dial over an ammeter, a voltage counter and power / temperature.
void WideUi::meterPanel(const BatteryView& b, const Model& m, int x, int y, int w, int h) {
  constexpr int kGap = 14, kLowH = 168;
  const bool down = linkDown(b);
  const int faceH = h - kLowH - kGap, right = x + w - 28;
  chargeDial(b, m, x, y, w, faceH, 2, 20);
  text(title(), view::stateWord(lookOf(b), b.alerts), x + 28 + kLampW, y + 29, kInk);
  text(title(), fit(title(), b.entry.name, 190), right, y + 29, kInk, 2);
  const int low = y + faceH - kRim - 20;
  text(small(), b.rssi < 0 ? fmt("BT %d dBm", b.rssi) : "BT --", x + 28, low - 2 * small().cap - 14, kInkSoft);
  if (!down) {
    const view::Estimate e = view::estimate(b.reading);
    if (e.kind == view::Estimate::Kind::Full || e.kind == view::Estimate::Kind::Left)
      text(small(), chrome::upper(view::estimateText(e)), x + 28, low - small().cap, kInkSoft);
    text(medium(), fmt("%d %%", b.reading.soc_pct), right, low - medium().cap, kInk, 2);
  }
  finishDial(b, x, y, w, faceH, x + 28, y + 42);

  const int ly = y + h - kLowH, pw = (w - 2 * kGap) / 3;
  // Ammeter, zero in the middle: the smallest range that holds the current.
  const float amps = down ? 0 : b.reading.current_a;
  int range = 20;
  for (int next : {50, 100, 200, 500})
    if (std::fabs(amps) > range) range = next;
  meterFace(x, ly, pw, kLowH, down);
  const int cx = x + pw / 2, cy = ly + kLowH - kPivotUp, r = std::min(kLowH - kPivotUp - kRim - 16, (pw / 2 - kRim - 12) * 100 / 84);
  for (int i = 0; i <= 10; i++) meterTick(cx, cy, scaleAngle(i / 10.0f), r - (i % 5 == 0 ? 16 : 9), r, i % 5 == 0 ? 1.5f : 1.0f);
  for (int side : {-1, 1}) {
    const float a = side * kHalf * 0.93f;
    text(tag(), std::to_string(range), cx + lroundf(sinf(a) * (r - 32)), cy - lroundf(cosf(a) * (r - 32)) - 9, kInk, 1);
  }
  text(tag(), "0 A", cx, cy - r - 25, kInk, 1);  // above the scale, clear of the needle
  text(tag(), "DIS", x + 16, ly + kLowH - 34, kInkSoft);
  text(tag(), "CHG", x + pw - 16, ly + kLowH - 34, kInkSoft, 2);
  if (canvas_) retro::lightFace(*canvas_, x + kRim, ly + kRim, pw - 2 * kRim, kLowH - 2 * kRim, down);
  meterNeedle(cx, cy, r - 2, 20, scaleAngle(0.5f + amps / (2.0f * range)));

  const view::Readout t = view::readout(b.reading, b.hasReading, m.unit, false);
  const int vx = x + pw + kGap, wx = x + w - pw;
  card(vx, ly, pw, kLowH);
  spaced(tag(), "VOLTS D.C.", vx + pw / 2, ly + 22, skin_->label, 3, 1);
  int vw = -3;
  for (char c : t.volts) vw += (c == '.' ? 14 : 46) + 3;
  drums(big(), t.volts, vx + (pw - vw) / 2, ly + 58, 46, 84, down, 0);

  card(wx, ly, pw, kLowH);
  const std::string watts = !b.hasReading ? "--" : b.reading.power_w * b.reading.power_w >= 1e6f ? fmt("%.0f", std::fabs(b.reading.power_w)) : t.watts;
  drums(medium(), watts, wx + pw - 14, ly + 18, 35, 60, down, 2);
  text(tag(), "WATTS", wx + 12, ly + 39, skin_->label);
  const std::string temp = b.hasReading ? fmt("%03d", view::toUnit(view::shownTempC(b.reading, b.alerts.isActive(AlertKind::TempHigh)), m.unit)) : "--";
  drums(medium(), temp, wx + pw - 14, ly + 90, 35, 60, down, 2);
  text(tag(), std::string("TEMP \xC2\xB0") + view::unitLetter(m.unit), wx + 12, ly + 111, skin_->label);
}

}  // namespace bms::ui::wide
