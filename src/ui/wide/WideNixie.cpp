// Nixie on the Tab5, after real IN-14 style tubes: glass with a pinched tip and a metal disc, a honeycomb mesh, all
// the unlit digits tangled behind the glowing one, red light at the foot, neon bulbs for points, on a black board.
#include <M5Unified.h>
#include <algorithm>
#include <cmath>
#include "core/TextFormat.h"
#include "ui/Chrome.h"
#include "ui/Ui.h"
#include "ui/retro/Tubes.h"
#include "ui/wide/Style.h"
#include "ui/wide/WideUi.h"

namespace bms::ui::wide {

namespace {

constexpr int kMargin = 16;
constexpr int kBaseH = 12;   // a tube's socket below the glass
constexpr int kPointW = 18;  // a neon bulb between two tubes
constexpr int kTubeGap = 6;  // between two tubes; half of it on each side belongs to the tube's picture
constexpr retro::TubeKit kKit{kBaseH, kTubeGap, kPointW};

const Font& digitFont(int glassH) { return glassH > 170 ? huge() : glassH > 100 ? nixieDigits() : big(); }

}  // namespace

int WideUi::glowText(const Font& f, const std::string& s, int x, int capTop, uint16_t bg, bool red, int align) {
  return retro::glowText(*gfx_, f.font, f.base, f.cap, s, x, capTop, bg, red, align);
}

void WideUi::tube(int x, int y, int w, int h, char ch, bool lit, bool red) {
  const Font& f = ch >= '0' && ch <= '9' ? digitFont(h) : h > 100 ? big() : medium();
  retro::tube(*gfx_, kKit, f.font, x, y, w, h, ch, lit, red, skin_->card);
}

void WideUi::neonPoint(int x, int y, int h, bool lit) { retro::neonPoint(*gfx_, kKit, x, y, h, lit); }
void WideUi::tubeBoard(int x, int y, int w) { retro::tubeBoard(*gfx_, kKit, x, y, w); }

void WideUi::neonBar(int x, int y, int w, int h, float part, int state) {
  retro::neonBar(*gfx_, x, y, w, h, part, state, skin_->card);
}

// A number on tubes w x h from x, on its board. Returns the width.
int WideUi::tubes(const std::string& s, int x, int y, int w, int h, bool lit, bool red) {
  const int start = x;
  for (char ch : s) {
    if (ch == '.') {
      neonPoint(x, y + h - h * 58 / 100, h * 58 / 100, lit);
      x += kPointW;
      continue;
    }
    tube(x, y, w, h, ch, lit, red);
    x += w + kTubeGap;
  }
  tubeBoard(start, y + h, x - start - kTubeGap);
  return x - start - kTubeGap;
}

// The charge on three tubes and a smaller one for %; unused places stay dark. Returns the width.
int WideUi::chargeTubes(const BatteryView& b, int x, int y, int w, int h, int pw, int ph) {
  const bool lit = !linkDown(b), red = lookOf(b) == view::Look::Alert;
  const std::string s = lit ? fmt("%3d", b.reading.soc_pct) : "   ";
  for (int i = 0; i < 3; i++) tube(x + i * (w + kTubeGap), y, w, h, s[i] == ' ' ? '8' : s[i], s[i] != ' ', red);
  tube(x + 3 * (w + kTubeGap), y + h - ph, pw, ph, '%', lit, red);
  tubeBoard(x, y + h, 3 * (w + kTubeGap) + pw);
  return 3 * (w + kTubeGap) + pw;
}

// + while charging, - while discharging, dark when idle or without a link.
void WideUi::signTube(const BatteryView& b, int x, int y, int w, int h) {
  const view::Mark mark = markOf(b);
  tube(x, y, w, h, mark == view::Mark::Down ? '-' : '+', mark != view::Mark::None, lookOf(b) == view::Look::Alert);
  tubeBoard(x + 6, y + h, w - 12);
}

void WideUi::nixiePairOfCards(const Model& m) {
  constexpr int kCardW = (kW - 3 * kMargin) / 2, kPad = 26;
  for (int i = 0; i < 2; i++) {
    const BatteryView& b = m.batteries[i];
    const BatteryReading& r = b.reading;
    const bool down = linkDown(b), red = lookOf(b) == view::Look::Alert;
    const int cx = kMargin + i * (kCardW + kMargin), x = cx + kPad, w = kCardW - 2 * kPad, right = x + w;
    card(cx, kTop, kCardW, kBottom - kTop);
    addHit(cx, kTop, kCardW, kBottom - kTop, Action::OpenDetail, i);
    const int nw = spaced(small(), fit(small(), b.entry.name, 200), x, kTop + 26, skin_->label, 3, 0);
    const std::string state = view::stateWord(lookOf(b), b.alerts);
    if (red) glowText(small(), state, x + nw + 28, kTop + 26, skin_->card, true, 0);
    else spaced(small(), state, x + nw + 28, kTop + 26, skin_->text, 2, 0);

    chargeTubes(b, x, kTop + 68, 118, 190, 82, 124);
    signTube(b, right - 66, kTop + 22, 66, 92);
    neonBar(x, kTop + 290, w, 26, down ? 0 : r.soc_pct / 100.0f, down ? 0 : red ? 2 : 1);

    const view::Readout t = view::readout(r, b.hasReading, m.unit, false);
    const uint16_t col = down ? skin_->grey : skin_->text;
    text(medium(), t.volts + " V", x, kTop + 340, col);
    text(medium(), t.amps + " A", x + 170, kTop + 340, col);
    text(medium(), t.watts + " W", x, kTop + 386, col);
    text(medium(), t.temp + " \xC2\xB0" + view::unitLetter(m.unit), x + 170, kTop + 386, col);
    const view::Estimate e = view::estimate(r);
    if (down) {
      text(small(), b.hasReading ? chrome::upper(ageText(b.ageS)) : "NO READING", right, kTop + 391, skin_->label, 2);
    } else if (e.kind == view::Estimate::Kind::Full || e.kind == view::Estimate::Kind::Left) {
      const bool full = e.kind == view::Estimate::Kind::Full;
      spaced(tag(), full ? "FULL IN" : "TIME LEFT", right, kTop + 346, skin_->label, 2, 2);
      glowText(medium(), view::durationText(e.minutes, false), right, kTop + 386, skin_->card, false, 2);
    }
    if (r.cell_count <= 8 || !b.hasReading) cells(b, m, x, kTop + 436, w, 76, 2);
    stats(b, x, kTop + 514, w);
  }
}

void WideUi::nixieGrid(const Model& m) {
  constexpr int kCardW = (kW - 3 * kMargin) / 2, kCardH = (kBottom - kTop - kMargin) / 2, kPad = 24;
  const int n = std::min<int>(m.batteries.size(), kMaxBatteries);
  for (int i = 0; i < kMaxBatteries; i++) {
    const int cx = kMargin + i % 2 * (kCardW + kMargin), cy = kTop + i / 2 * (kCardH + kMargin);
    const int x = cx + kPad, w = kCardW - 2 * kPad, right = x + w;
    card(cx, cy, kCardW, kCardH);
    if (i >= n) {
      spaced(small(), "EMPTY SLOT \xC2\xB7 TAP TO PAIR", cx + kCardW / 2, cy + kCardH / 2 - 10, skin_->grey, 2, 1);
      addHit(cx, cy, kCardW, kCardH, Action::OpenPair);
      continue;
    }
    const BatteryView& b = m.batteries[i];
    const bool down = linkDown(b), red = lookOf(b) == view::Look::Alert;
    addHit(cx, cy, kCardW, kCardH, Action::OpenDetail, i);
    const int nw = spaced(small(), fit(small(), b.entry.name, 200), x, cy + 24, skin_->label, 3, 0);
    if (red) glowText(small(), view::lookLabel(lookOf(b), b.alerts), x + nw + 24, cy + 24, skin_->card, true, 0);
    chargeTubes(b, x, cy + 60, 82, 128, 58, 88);
    const int vx = x + 352;
    if (down) {
      spaced(small(), view::lookLabel(lookOf(b), b.alerts), vx, cy + 104, skin_->label, 3, 0);
      text(small(), b.hasReading ? chrome::upper(ageText(b.ageS)) : "NO READING", vx, cy + 142, skin_->grey);
    } else {
      signTube(b, right - 52, cy + 18, 52, 70);
      const view::Readout t = view::readout(b.reading, true, m.unit, false);
      text(medium(), t.volts + " V", vx, cy + 66, skin_->text);
      text(medium(), t.amps + " A", vx, cy + 114, skin_->text);
      glowText(medium(), t.watts + " W", vx, cy + 162, skin_->card, red, 0);
    }
    neonBar(x, cy + 220, w, 24, down ? 0 : b.reading.soc_pct / 100.0f, down ? 0 : red ? 2 : 1);
  }
}

// The left side of a battery's own screen.
void WideUi::nixiePanel(const BatteryView& b, const Model& m, int x0, int y, int w0, int h) {
  constexpr int kPad = 24;
  const BatteryReading& r = b.reading;
  const bool down = linkDown(b), red = lookOf(b) == view::Look::Alert;
  const int x = x0 + kPad, w = w0 - 2 * kPad, right = x + w;
  card(x0, y, w0, h);
  spaced(small(), fit(small(), b.entry.name, 260), x, y + 26, skin_->label, 3, 0);
  const int cw = chargeTubes(b, x, y + 64, 124, 200, 90, 134);

  const int sx = (x + cw + right) / 2 + 6;  // the column right of the charge
  signTube(b, sx - 40, y + 30, 80, 112);
  const std::string state = view::stateWord(lookOf(b), b.alerts);
  if (red) glowText(small(), state, sx, y + 172, skin_->card, true, 1);
  else spaced(tag(), state, sx, y + 174, skin_->text, 2, 1);
  const view::Estimate e = view::estimate(r);
  if (down) {
    text(tag(), b.hasReading ? chrome::upper(ageText(b.ageS)) : "NO READING", sx, y + 208, skin_->label, 1);
  } else if (e.kind == view::Estimate::Kind::Full || e.kind == view::Estimate::Kind::Left) {
    glowText(title(), view::durationText(e.minutes, false), sx, y + 240, skin_->card, false, 1);  // first: its glow reaches up
    spaced(tag(), e.kind == view::Estimate::Kind::Full ? "FULL IN" : "TIME LEFT", sx, y + 208, skin_->label, 2, 1);
  }

  neonBar(x, y + 296, w, 30, down ? 0 : r.soc_pct / 100.0f, down ? 0 : red ? 2 : 1);
  for (int i = 0; i <= 4; i++) gfx_->fillRect(x + 14 + i * (w - 30) / 4, y + 336, 2, 9, skin_->label);

  // Volts, amps, watts and temperature on small tubes; fewer decimals for a large number, so all four fit.
  constexpr int kSmallW = 40, kSmallH = 76;
  const auto width = [](const std::string& s) {
    int sum = -kTubeGap;
    for (char c : s) sum += c == '.' ? kPointW : kSmallW + kTubeGap;
    return sum;
  };
  const view::Readout t = view::readout(r, b.hasReading, m.unit, b.alerts.isActive(AlertKind::TempHigh));
  const std::string group[] = {t.volts, std::fabs(r.current_a) < 10 ? t.amps : fmt("%+.1f", r.current_a),
                               std::fabs(r.power_w) < 100 ? t.watts : fmt("%.0f", std::fabs(r.power_w)), t.temp};
  const std::string label[] = {"VOLTS", "AMPS", "WATTS", std::string("\xC2\xB0") + view::unitLetter(m.unit)};
  int sum = 0;
  for (const std::string& s : group) sum += width(s);
  const int gap = std::max(8, (w - sum) / 3);
  int gx = x;
  for (int i = 0; i < 4; i++) {
    tubes(b.hasReading ? group[i] : "88", gx, y + 366, kSmallW, kSmallH, !down, i == 3 && b.alerts.isActive(AlertKind::TempHigh));
    spaced(tag(), label[i], gx + (b.hasReading ? width(group[i]) : width("88")) / 2, y + 472, skin_->label, 3, 1);
    gx += (b.hasReading ? width(group[i]) : width("88")) + gap;
  }
  if (b.hasReading) text(small(), fmt("%.1f / %.1f Ah", r.remaining_ah, r.full_ah), x, y + 516, skin_->label);
  text(small(), b.rssi < 0 ? fmt("BT %d dBm", b.rssi) : "BT --", right, y + 516, skin_->label, 2);
}

}  // namespace bms::ui::wide
