// Matrix on the Tab5: everything is written in 5x7 LED dots. Big digits sit on panels that show their unlit LEDs too.
// A battery's colour is what it does: green charging or idle, amber discharging, red with an alert.
#include <M5Unified.h>
#include <algorithm>
#include <cmath>
#include "core/TextFormat.h"
#include "ui/Chrome.h"
#include "ui/Ui.h"
#include "ui/retro/Dots.h"
#include "ui/wide/Style.h"
#include "ui/wide/WideUi.h"

namespace bms::ui::wide {

namespace {

constexpr int kMargin = 16;
constexpr int kPanelPad = 5, kPanelGap = 8;

}  // namespace

uint16_t WideUi::matrixColour(const BatteryView& b) const {
  if (linkDown(b)) return skin_->grey;
  if (lookOf(b) == view::Look::Alert) return skin_->red;
  return markOf(b) == view::Mark::Down ? skin_->amber : skin_->green;
}

// The charge on four panels: three digits and %.
void WideUi::chargePanels(const BatteryView& b, int x, int y, int pitch) {
  const std::string s = linkDown(b) ? " -- " : fmt("%3d%%", b.reading.soc_pct);
  for (int i = 0; i < 4; i++) retro::ledPanel(*gfx_, s[i], x + i * (5 * pitch + 2 * kPanelPad + kPanelGap), y, pitch, kPanelPad, matrixColour(b), skin_->track);
}

void WideUi::matrixPairOfCards(const Model& m) {
  constexpr int kCardW = (kW - 3 * kMargin) / 2, kPad = 24;
  for (int i = 0; i < 2; i++) {
    const BatteryView& b = m.batteries[i];
    const BatteryReading& r = b.reading;
    const bool down = linkDown(b);
    const uint16_t col = matrixColour(b);
    const int cx = kMargin + i * (kCardW + kMargin), x = cx + kPad, w = kCardW - 2 * kPad, right = x + w;
    card(cx, kTop, kCardW, kBottom - kTop);
    addHit(cx, kTop, kCardW, kBottom - kTop, Action::OpenDetail, i);
    const int sw = text(title(), view::stateWord(lookOf(b), b.alerts), right, kTop + 22, down ? skin_->red : col, 2);
    text(title(), fit(title(), b.entry.name, w - sw - 24), x, kTop + 22, skin_->label);
    chargePanels(b, x + (w - 544) / 2, kTop + 66, 24);
    retro::ledBar(*gfx_, x, kTop + 262, w, 26, 24, down ? 0 : r.soc_pct / 100.0f, col, skin_->track);

    const view::Readout t = view::readout(r, b.hasReading, m.unit, false);
    text(medium(), t.volts + "V", x, kTop + 310, col);
    text(medium(), t.amps + "A", x + 192, kTop + 310, col);
    text(medium(), t.watts + "W", x, kTop + 354, col);
    text(medium(), t.temp + "\xC2\xB0" + view::unitLetter(m.unit), x + 192, kTop + 354, col);
    const view::Estimate e = view::estimate(r);
    if (down) {
      text(small(), b.hasReading ? chrome::upper(ageText(b.ageS)) : "NO READING", right, kTop + 358, skin_->label, 2);
    } else if (e.kind == view::Estimate::Kind::Full || e.kind == view::Estimate::Kind::Left) {
      text(tag(), e.kind == view::Estimate::Kind::Full ? "FULL IN" : "LEFT", right, kTop + 314, skin_->label, 2);
      text(medium(), view::durationText(e.minutes, false), right, kTop + 354, col, 2);
    }
    if (r.cell_count <= 8 || !b.hasReading) cells(b, m, x, kTop + 414, w, 76, 2);
    stats(b, x, kTop + 506, w);
  }
}

// Three or four batteries: a line each, over the whole width.
void WideUi::matrixRows(const Model& m) {
  constexpr int kRowH = (kBottom - kTop) / kMaxBatteries, kX = 24, kRight = kW - 24, kBarX = 500;
  const int n = std::min<int>(m.batteries.size(), kMaxBatteries);
  for (int i = 0; i < kMaxBatteries; i++) {
    const int y = kTop + i * kRowH;
    if (i > 0) gfx_->fillRect(kX, y - 2, kRight - kX, 2, skin_->rule);
    if (i >= n) {
      text(title(), "EMPTY SLOT \xC2\xB7 TAP TO PAIR", kW / 2, y + 54, skin_->label, 1);
      addHit(0, y, kW, kRowH, Action::OpenPair);
      continue;
    }
    const BatteryView& b = m.batteries[i];
    const BatteryReading& r = b.reading;
    const uint16_t col = matrixColour(b);
    addHit(0, y, kW, kRowH, Action::OpenDetail, i);
    text(big(), fit(big(), b.entry.name, 280), kX, y + 22, col);
    if (linkDown(b)) {
      text(big(), chrome::upper(view::lookLabel(lookOf(b), b.alerts)), kBarX, y + 22, skin_->red);
      text(medium(), b.hasReading ? chrome::upper(ageText(b.ageS)) : "NO READING", kBarX, y + 84, skin_->label);
      continue;
    }
    text(big(), fmt("%3d%%", r.soc_pct), 316, y + 22, col);
    retro::ledBar(*gfx_, kBarX, y + 22, 480, 41, 20, r.soc_pct / 100.0f, col, skin_->track);
    text(big(), fmt("%+.0fW", std::fabs(r.power_w) < 0.5f ? 0.0f : r.power_w), kRight, y + 22, col, 2);
    const view::Readout t = view::readout(r, true, m.unit, false);
    text(medium(), t.volts + "V", kX, y + 84, col);
    text(medium(), t.amps + "A", 220, y + 84, col);
    text(medium(), t.temp + "\xC2\xB0" + view::unitLetter(m.unit), 400, y + 84, col);
    text(medium(), view::stateWord(lookOf(b), b.alerts), kBarX + 34, y + 84, col);
    const view::Estimate e = view::estimate(r);
    if (e.kind == view::Estimate::Kind::Full || e.kind == view::Estimate::Kind::Left)
      text(medium(), (e.kind == view::Estimate::Kind::Full ? "FULL IN " : "LEFT ") + view::durationText(e.minutes, false), kRight,
           y + 84, skin_->label, 2);
  }
}

// The left side of a battery's own screen.
void WideUi::matrixPanel(const BatteryView& b, const Model& m, int x0, int y, int w0, int h) {
  constexpr int kPad = 24;
  const BatteryReading& r = b.reading;
  const bool down = linkDown(b);
  const uint16_t col = matrixColour(b);
  const int x = x0 + kPad, w = w0 - 2 * kPad, right = x + w;
  card(x0, y, w0, h);
  const int sw = text(title(), view::stateWord(lookOf(b), b.alerts), right, y + 22, down ? skin_->red : col, 2);
  text(title(), fit(title(), b.entry.name, w - sw - 24), x, y + 22, skin_->label);
  chargePanels(b, x + (w - 584) / 2, y + 62, 26);
  retro::ledBar(*gfx_, x, y + 270, w, 26, 25, down ? 0 : r.soc_pct / 100.0f, col, skin_->track);
  if (b.hasReading) text(medium(), fmt("%.1f/%.1fAh", r.remaining_ah, r.full_ah), x, y + 312, skin_->label);
  const view::Estimate e = view::estimate(r);
  if (!down && (e.kind == view::Estimate::Kind::Full || e.kind == view::Estimate::Kind::Left))
    text(medium(), (e.kind == view::Estimate::Kind::Full ? "FULL " : "LEFT ") + view::durationText(e.minutes, false), right, y + 312, col, 2);
  const view::Readout t = view::readout(r, b.hasReading, m.unit, b.alerts.isActive(AlertKind::TempHigh));
  const struct {
    const char* label;
    std::string value;
  } values[] = {{"VOLT", t.volts + "V"}, {"AMPS", t.amps + "A"}, {"WATT", t.watts + "W"},
                {"TEMP", t.temp + "\xC2\xB0" + view::unitLetter(m.unit)}};
  for (int i = 0; i < 4; i++) {
    const int vx = x + i % 2 * 310, vy = y + 356 + i / 2 * 82;
    text(tag(), values[i].label, vx, vy, skin_->label);
    text(big(), values[i].value, vx, vy + 26, col);
  }
  text(tag(), b.rssi < 0 ? fmt("BT %d dBm", b.rssi) : "BT --", x, y + 522, skin_->label);
  if (down) text(tag(), b.hasReading ? chrome::upper(ageText(b.ageS)) : "NO READING", right, y + 522, skin_->label, 2);
}

}  // namespace bms::ui::wide
