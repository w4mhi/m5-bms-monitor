// Neon's battery views: the empty state, the overviews for 2 and 3-4 batteries, the single view (also each
// PREV/NEXT battery view) and its cells page.
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <string>
#include "core/TextFormat.h"
#include "ui/Chrome.h"
#include "ui/Neon.h"

namespace bms::ui::neon {

namespace {

// Rows from a smooth font's text top to its baseline (the VLW font's ascent): text standing on baseline y is drawn
// with its top at y - k...Base.
constexpr int kSmallBase = 16;   // smallFont(): caps on rows 5..15
constexpr int kValueBase = 23;   // valueFont(): digits on rows 8..22
constexpr int kSocBase = 41;     // socFont(): digits on rows 12..40
constexpr int kSocBigBase = 75;  // socBigFont(): digits on rows 23..74

const char* const kDot = " \xC2\xB7 ";  // " · "

// bms::fitText measured as text() draws it: cut by whole UTF-8 characters, with "..".
std::string fitText(lgfx::LovyanGFX& g, const lgfx::IFont* f, const std::string& s, int maxW) {
  return bms::fitText(s, maxW, [&](const std::string& t) { return textW(g, f, t); });
}

// Lit cells of a 10-cell battery icon, and its pulse cell (view::pulseSegment): on a fresh reading that is charging
// (view::flow), the first unlit cell; -1 = none (no fresh reading, not charging, or every cell lit). The pulse cell is
// drawn at Model::pulse (animating, or a `demo pulse` level), else at kPulseStatic.
int litCells(const BatteryView& b) { return b.hasReading ? view::litSegments(b.reading.soc_pct, view::kBatterySegments) : 0; }
int pulseCell(const BatteryView& b) {
  return view::pulseSegment(b.hasReading, b.stale, b.reading.current_a, b.reading.soc_pct, view::kBatterySegments);
}
constexpr int kPulseStatic = 96;
int pulseLevelOf(const Model& m) { return m.pulse >= 0 ? m.pulse : kPulseStatic; }

// The empty state: a dashed outline with the same words as HUD; a tap anywhere in the content area opens Pair.
void drawEmpty(lgfx::LovyanGFX& g, std::vector<Hit>& hits) {
  dashedRect(g, 30, 70, 260, 90, kGrey);
  // titleFont() caps sit 6 rows below the text top, smallFont() caps 5: caps on rows 99..109 and 120..130.
  const std::string title = "NO BATTERIES PAIRED", hint = "TAP TO PAIR";
  text(g, titleFont(), title, 160 - textW(g, titleFont(), title) / 2, 93, kText);
  text(g, smallFont(), hint, 160 - textW(g, smallFont(), hint) / 2, 115, kLabel);
  hits.push_back({0, kContentTop, 320, kContentBottom - kContentTop + 1, Action::OpenPair, 0});
}

// --- Single view -------------------------------------------------------------------------------------------------

constexpr int kTextX = 92;  // left edge of the text column right of the battery

// Synthwave floor behind the value grid: horizontal lines closing up towards the horizon and lines fanning out from
// a vanishing point above it, all clipped to x 84..319, y 166..220.
void floorGrid(lgfx::LovyanGFX& g) {
  constexpr int x0 = 84, x1 = 319, y0 = 166, y1 = 220, vx = 200, vy = 150;
  g.setClipRect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
  for (int y : {166, 170, 176, 184, 194, 206, 220}) g.drawFastHLine(x0, y, x1 - x0 + 1, kMagentaDim);
  for (int k = 0; k <= 9; k++) g.drawLine(vx, vy, x0 + 26 * k, y1, kMagentaDim);
  g.clearClipRect();
}

// "20Ah · BT -67dBm": the capacity (left out when unknown) in kLabel, the Bluetooth signal in its band colour.
void infoLine(lgfx::LovyanGFX& g, const BatteryView& b, int x, int top) {
  if (b.hasReading && b.reading.full_ah > 0) {
    const uint16_t c = linkDown(b) ? kGrey : kLabel;
    x += text(g, smallFont(), fmt("%ldAh", std::lround(b.reading.full_ah)), x, top, c);
    x += text(g, smallFont(), kDot, x, top, c);
  }
  text(g, smallFont(), b.rssi < 0 ? fmt("BT %ddBm", b.rssi) : std::string("BT --"), x, top,
       bleColor(view::bleSignal(b.rssi)));
}

// The big SOC standing on `baseline`: glowing digits, then % in the battery colour; "--" without a reading. Returns
// its right edge (one past the last column).
int socBig(lgfx::LovyanGFX& g, const BatteryView& b, int x, int baseline, uint16_t col) {
  if (!b.hasReading) return x + glowText(g, socBigFont(), "--", x, baseline - kSocBigBase, kGrey);
  const int w = glowText(g, socBigFont(), fmt("%d", b.reading.soc_pct), x, baseline - kSocBigBase,
                         linkDown(b) ? kGrey : kText);
  return x + w + 3 + text(g, socFont(), "%", x + w + 3, baseline - kSocBase, col);
}

struct Value {
  const char* label;
  std::string num;
  std::string unit;
  uint16_t col;
};

// VOLT, AMPS (signed), WATT and the shown temperature (red while the TEMP alert is active); "--" without a reading.
std::array<Value, 4> values(const BatteryView& b, TempUnit u) {
  const bool k = b.hasReading;
  const uint16_t col = linkDown(b) ? kGrey : kText;
  const bool hot = !linkDown(b) && b.alerts.isActive(AlertKind::TempHigh);  // the alert looks at all six sensors
  const view::Readout t = view::readout(b.reading, k, u, hot);
  return {{
      {"VOLT", t.volts, " V", col},
      {"AMPS", t.amps, " A", col},
      {"WATT", t.watts, " W", col},
      {"TEMP", t.temp, k ? std::string("\xC2\xB0") + view::unitLetter(u) : "", hot ? kRed : col},
  }};
}

// Label in tagFont() (caps on rows 3..11 below `top`), the value 7 rows lower in valueFont() (digits on rows 8..22,
// so their tops are 12 px below the label's caps) and its unit in smallFont() on the same baseline.
void drawValue(lgfx::LovyanGFX& g, const Value& v, int x, int top) {
  text(g, tagFont(), v.label, x, top, kLabel);
  const int vt = top + 7;
  const int w = text(g, valueFont(), v.num, x, vt, v.col);
  text(g, smallFont(), v.unit, x + w + (v.unit.compare(0, 1, " ") == 0 ? 0 : 1), vt + kValueBase - kSmallBase, kLabel);
}

void drawSingle(lgfx::LovyanGFX& g, std::vector<Hit>& hits, std::vector<PulseCell>& pulses, const Model& m, int idx) {
  const BatteryView& b = m.batteries[idx];
  const BatteryReading& r = b.reading;
  const view::Look l = lookOf(b);
  const uint16_t col = batteryColor(b);
  const bool k = b.hasReading;

  floorGrid(g);  // first: everything else is drawn over it

  // Left: the vertical battery with its pulse cell while charging.
  const int lit = litCells(b);
  battery(g, 10, 30, 64, 186, true, view::kBatterySegments, lit, col, pulseCell(b), pulseLevelOf(m), pulses);
  hits.push_back({6, 24, 76, 196, Action::ToggleCells, 0});

  // Right: name, info line, SOC, pill, then the 2x2 values on the floor.
  glowText(g, titleFont(), fitText(g, titleFont(), b.entry.name, 220), kTextX, 24, kMagenta);  // caps 30..40
  infoLine(g, b, kTextX, 44);                                                                   // caps 49..59
  const int socRight = socBig(g, b, kTextX, 124, col);                                          // digits 72..123
  hits.push_back({88, 60, 150, 72, Action::ToggleCells, 0});

  // The direction mark 10 px after the %, centred on the digits: rows 88..107 (halo 86..109). Even at 100 % it ends
  // at x 274 (halo 277).
  constexpr int kMarkW = 24, kMarkH = 20, kMarkGap = 10;
  directionMark(g, b, m.blinkOn, socRight + kMarkGap + kMarkW / 2, (72 + 124 - kMarkH) / 2, kMarkW, kMarkH);

  std::string p = view::pillText(l, b.alerts, view::estimate(r), b.ageS, k);
  if (pillW(g, l, p) > 224) p = view::stateWord(l, b.alerts);
  pill(g, kTextX, 132, l, p, col);  // rows 132..150

  const std::array<Value, 4> v = values(b, unitOf(m));
  for (int i = 0; i < 4; i++) drawValue(g, v[i], i % 2 ? 206 : kTextX, i < 2 ? 155 : 186);  // caps 158..184, 189..215
}

// --- Cells page --------------------------------------------------------------------------------------------------

void drawCells(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m, int idx) {
  const BatteryView& b = m.batteries[idx];
  const BatteryReading& r = b.reading;
  const bool down = linkDown(b);
  const bool k = b.hasReading;
  const uint16_t valCol = down ? kGrey : kText;
  const TempUnit u = unitOf(m);
  hits.push_back({0, kContentTop, 210, 196 - kContentTop, Action::ToggleCells, 0});

  // Title: NAME // CELLS, then the direction mark 8 px after it, centred on the caps (rows 30..40). A long name is
  // cut shorter to make room for the mark, which then still ends by x 311 (halo 314).
  constexpr int kMarkW = 14, kMarkH = 11, kMarkGap = 8;
  const std::string tail = " // CELLS";
  const bool marked = markOf(b) != view::Mark::None;  // its room is kept, also while ▼ blinks off
  const std::string name =
      fitText(g, titleFont(), b.entry.name, 304 - textW(g, titleFont(), tail) - (marked ? kMarkGap + kMarkW : 0));
  const int titleW = glowText(g, titleFont(), name + tail, 8, 24, kMagenta);
  directionMark(g, b, m.blinkOn, 8 + titleW + kMarkGap + kMarkW / 2, 30, kMarkW, kMarkH);

  // Left: one row per cell, up to 8 per column. The bar spans the cell_low_v..cell_high_v alert limits.
  const int n = k ? std::min<int>(r.cell_count, kMaxCells) : 0;
  if (n == 0) {
    text(g, smallFont(), k ? "NO CELL DATA" : "NO READING YET", 8, 60, kGrey);
  } else {
    const AlertLimits lim = m.settings ? m.settings->alerts : AlertLimits{};
    const int lo = static_cast<int>(std::lround(lim.cell_low_v * 1000.0f));
    const int hi = static_cast<int>(std::lround(lim.cell_high_v * 1000.0f));
    const int cols = n > 8 ? 2 : 1;
    const int rows = (n + cols - 1) / cols;
    const int pitch = std::min(30, 126 / rows);
    // Up to 16 cells (8 rows) the pitch is 15+ and smallFont() (caps 11 rows) fits; 17-24 cells need 9-12 rows at
    // a 10-14 px pitch, where tagFont() (caps 9 rows) does.
    const bool small = pitch >= 14;
    const lgfx::IFont* f = small ? smallFont() : tagFont();
    const int colW = cols == 1 ? 200 : 100;
    const int segs = cols == 1 ? 14 : 5;
    const int numX = small ? 28 : 30, barX = cols == 1 ? 82 : 72;
    const int barW = cols == 1 ? 110 : 24;
    for (int i = 0; i < n; i++) {
      const int x = 8 + (i / rows) * colW, top = 48 + (i % rows) * pitch;
      const int mv = r.cells_mv[i];
      const bool out = mv < lo || mv > hi;
      int lit = hi > lo ? static_cast<int>(std::lround(static_cast<float>(mv - lo) * segs / (hi - lo))) : 0;
      lit = std::max(out ? 1 : 0, std::min(segs, lit));
      text(g, f, fmt("C%d", i + 1), x, top, kLabel);
      text(g, f, fmt("%.3f", mv / 1000.0f), x + numX, top, out && !down ? kRed : valCol);
      // Centred on the caps: smallFont() rows 5..15, tagFont() rows 3..11.
      // segBar's equal cells match the old Neon bars only as barW + gap divides by segs (112/14, 25/5): keep it so.
      chrome::segBar(g, x + barX, small ? top + 6 : top + 4, barW, small ? 8 : 6, segs, lit,
                     down ? kGrey : (out ? kRed : kGreen), kTrack, cols == 1 ? 2 : 1);
    }
  }

  // Right: the six temperatures two per row, then the capacity.
  g.drawFastVLine(206, 48, 116, kMagentaDim);
  static const char* const kTempNames[] = {"T1", "T2", "T3", "T4", "MOS", "AMB"};
  static const int kTempIdx[] = {0, 1, 2, 3, 5, 4};  // temps_c holds T1..T4, ambient, MOS
  const std::string unit = std::string("\xC2\xB0") + view::unitLetter(u);
  for (int t = 0; t < 6; t++) {
    const int x = 214 + (t % 2) * 52, top = 46 + (t / 2) * 30;  // label caps top+3..11, value caps top+15..25
    text(g, tagFont(), kTempNames[t], x, top, kLabel);
    if (!k) {
      text(g, smallFont(), "--", x, top + 10, kGrey);
      continue;
    }
    const int w = text(g, smallFont(), std::to_string(view::toUnit(r.temps_c[kTempIdx[t]], u)), x, top + 10, valCol);
    text(g, smallFont(), unit, x + w + 1, top + 10, kLabel);
  }
  text(g, tagFont(), "CAPACITY AH", 214, 136, kLabel);
  const char* ahFmt = r.full_ah >= 100.0f ? "%.1f/%.1f" : "%.2f/%.2f";
  text(g, smallFont(), k ? fmt(ahFmt, r.remaining_ah, r.full_ah) : "--", 214, 146, valCol);

  // Bottom: MIN 3.314 · MAX 3.329 · SPREAD 15mV, then CYCLES 12 · SOH 100%. Labels and units kLabel.
  struct Stat {
    const char* label;
    std::string value;
    const char* unit;
  };
  const auto line = [&](int top, std::initializer_list<Stat> stats) {
    int x = 8;
    for (const Stat& s : stats) {
      if (x > 8) x += text(g, smallFont(), kDot, x, top, kLabel);
      x += text(g, smallFont(), std::string(s.label) + " ", x, top, kLabel);
      x += text(g, smallFont(), s.value, x, top, s.value == "--" ? kGrey : valCol);
      if (*s.unit && s.value != "--") x += 2 + text(g, smallFont(), s.unit, x + 2, top, kLabel);
    }
  };
  const bool cells = k && r.cell_count > 0;
  line(170, {{"MIN", cells ? fmt("%.3f", r.cellMinMv() / 1000.0f) : "--", ""},
             {"MAX", cells ? fmt("%.3f", r.cellMaxMv() / 1000.0f) : "--", ""},
             {"SPREAD", cells ? std::to_string(r.cellSpreadMv()) : "--", "mV"}});
  line(194, {{"CYCLES", k ? std::to_string(r.cycles) : "--", ""},
             {"SOH", k ? fmt("%u%%", r.soh_pct) : "--", ""}});

  if (!m.demo) {  // demo batteries are not in the settings
    constexpr int bx = 232, by = 194, bw = 80, bh = 22;
    const uint16_t c = m.confirmRemove ? kRed : kLabel;
    const char* t = m.confirmRemove ? "CONFIRM" : "REMOVE";
    g.fillRect(bx, by, bw, bh, kPanel);
    g.drawRect(bx, by, bw, bh, c);
    text(g, smallFont(), t, bx + (bw - textW(g, smallFont(), t)) / 2, by, c);  // caps on rows 199..209
    hits.push_back({bx, by, bw, bh, Action::RemoveBattery, idx});  // last: wins over the ToggleCells area
  }
}

// --- Overviews ---------------------------------------------------------------------------------------------------

// A link-down battery's line: "NO LINK · 12 MIN AGO", "NO REPLY · 12 MIN AGO", "NO LINK · NO READING" and, before
// the first reading, "WAITING · NO READING".
std::string linkDownText(const BatteryView& b) {
  return std::string(view::lookLabel(lookOf(b), b.alerts)) + kDot +
         (b.hasReading ? chrome::upper(ageText(b.ageS)) : std::string("NO READING"));
}

// A value as one word: "13.28V", "+4.20A", "55.8W", "26°C".
std::string valueWord(const Value& v) { return v.num + (v.unit.compare(0, 1, " ") == 0 ? v.unit.substr(1) : v.unit); }

// 2 batteries: a row each at y0 = 22 and 122, split by a dim rule at y 120.
//   NAME (▲ STATE)                    ▲ 87%   name caps y0+8..18 with the pill beside them; SOC digits y0+5..33,
//   [=========== battery ===========]>        the direction mark 10 px left of them; battery y0+40..69
//   13.28V +4.20A 55.8W 26°C  FULL IN 3H 06M  caps y0+81..91
// The two value lines share their columns, so the values line up; the estimate is right-aligned.
void drawPair2(lgfx::LovyanGFX& g, std::vector<Hit>& hits, std::vector<PulseCell>& pulses, const Model& m) {
  constexpr int kLeft = 8, kRight = 312, kMaxGap = 12, kMinGap = 6;
  constexpr int kMarkW = 20, kMarkH = 16, kMarkGap = 10;
  const TempUnit u = unitOf(m);
  std::array<std::array<Value, 4>, 2> vals;
  std::array<std::string, 2> est;  // only while charging or discharging with a known estimate
  std::array<int, 4> colW{};
  for (int i = 0; i < 2; i++) {
    const BatteryView& b = m.batteries[i];
    vals[i] = values(b, u);
    if (linkDown(b)) continue;
    for (int c = 0; c < 4; c++) colW[c] = std::max(colW[c], textW(g, smallFont(), valueWord(vals[i][c])));
    const view::Estimate e = view::estimate(b.reading);
    if (e.kind == view::Estimate::Kind::Full || e.kind == view::Estimate::Kind::Left)
      est[i] = chrome::upper(view::estimateText(e));
  }
  const int colsW = colW[0] + colW[1] + colW[2] + colW[3];
  const auto fits = [&](int i, int gap) {
    return !est[i].empty() && colsW + 4 * gap + textW(g, smallFont(), est[i]) <= kRight - kLeft;
  };
  // The gaps shrink from 12 to 6 px until each estimate that can fit does; one that cannot is left out.
  int gap = kMaxGap;
  while (gap > kMinGap && ((fits(0, kMinGap) && !fits(0, gap)) || (fits(1, kMinGap) && !fits(1, gap)))) gap--;

  g.drawFastHLine(kLeft, 120, kRight - kLeft, kMagentaDim);
  for (int i = 0; i < 2; i++) {
    const BatteryView& b = m.batteries[i];
    const view::Look l = lookOf(b);
    const uint16_t col = batteryColor(b);
    const int y0 = 22 + 100 * i;
    hits.push_back({0, y0 - 2, 320, 100, Action::OpenDetail, i});

    // SOC right-aligned, standing on y0 + 34: glowing digits, then % in smallFont; "--" without a reading.
    int socX = kRight;
    if (b.hasReading) {
      const int pctW = textW(g, smallFont(), "%");
      const std::string s = fmt("%d", b.reading.soc_pct);
      socX -= pctW + 2 + textW(g, socFont(), s);
      glowText(g, socFont(), s, socX, y0 + 34 - kSocBase, col);
      text(g, smallFont(), "%", kRight - pctW, y0 + 34 - kSmallBase, col);
    } else {
      socX -= textW(g, socFont(), "--");
      glowText(g, socFont(), "--", socX, y0 + 34 - kSocBase, kGrey);
    }

    // The direction mark: its right edge 10 px left of the SOC, centred on the digits: rows y0+11..26 (halo
    // y0+9..28).
    directionMark(g, b, m.blinkOn, socX - kMarkGap - kMarkW / 2, y0 + 11, kMarkW, kMarkH);
    // The mark's left edge, else the SOC's: its room is kept, also while ▼ blinks off.
    const int clearX = markOf(b) != view::Mark::None ? socX - kMarkGap - kMarkW : socX;

    // Name, then the state pill 8 px after it (rows y0+4..22, its caps on the name's rows) and 8 px clear of the
    // mark or SOC. When the name would be cut beside the long word (CHARGING, DISCHARGING), the pill takes the short
    // one (CHG, DIS); only then does the name give way. 7-character names such as "ECO1A2B" stay whole at 0-100 % either way.
    const auto nameRoom = [&](const std::string& w) { return clearX - kLeft - pillW(g, l, w) - 16; };
    std::string word = view::stateWord(l, b.alerts);
    if (textW(g, titleFont(), b.entry.name) > nameRoom(word)) word = view::lookLabel(l, b.alerts);
    const std::string name = fitText(g, titleFont(), b.entry.name, nameRoom(word));
    const int nw = text(g, titleFont(), name, kLeft, y0 + 2, kText);
    pill(g, kLeft + nw + 8, y0 + 4, l, word, col);

    const int lit = litCells(b);
    battery(g, kLeft, y0 + 40, 296, 30, false, view::kBatterySegments, lit, col, pulseCell(b), pulseLevelOf(m),
            pulses);

    const int top = y0 + 76;
    if (linkDown(b)) {
      text(g, smallFont(), linkDownText(b), kLeft, top, kGrey);
      continue;
    }
    int x = kLeft;
    for (int c = 0; c < 4; c++) {
      text(g, smallFont(), valueWord(vals[i][c]), x, top, vals[i][c].col);
      x += colW[c] + gap;
    }
    if (fits(i, gap)) {  // "FULL IN " / "LEFT " in kLabel, the time in kText
      const std::string& e = est[i];
      const size_t split = std::min(e.find_first_of("0123456789>"), e.size());
      x = kRight - textW(g, smallFont(), e);
      x += text(g, smallFont(), e.substr(0, split), x, top, kLabel);
      text(g, smallFont(), e.substr(split), x, top, kText);
    }
  }
}

// 3-4 batteries: four slots of 50 px (y0 = 22 + 50 j), their content on rows y0+8..39:
//   [ NAME ] [=== battery ===]> ▲ 87%   +55.8W        name box, mini battery, direction mark, SOC (digits
//                                    CHG · 26°C       y0+16..30), then the power (caps y0+10..20) over
//                                                     state · temperature (y0+28..38)
// A link-down battery shows its age in a dashed outline after the name box; a missing one a dashed EMPTY SLOT.
void drawGrid(lgfx::LovyanGFX& g, std::vector<Hit>& hits, std::vector<PulseCell>& pulses, const Model& m) {
  constexpr int kBoxX = 6, kBoxW = 68, kBatX = 80, kBatW = 74, kSocRight = 230, kRight = 314;
  constexpr int kBatEnd = kBatX + kBatW + 6;  // one past the battery's nub (battery(): x + w - 2 .. x + w + 5)
  constexpr int kMarkW = 14, kMarkH = 11;
  const int n = std::min<int>(static_cast<int>(m.batteries.size()), kMaxBatteries);
  const TempUnit u = unitOf(m);
  for (int j = 0; j < kMaxBatteries; j++) {
    const int y0 = 22 + 50 * j;
    if (j >= n) {
      dashedRect(g, kBoxX, y0 + 8, kRight - kBoxX, 32, kGrey);
      const std::string t = "EMPTY SLOT";
      text(g, tagFont(), t, 160 - textW(g, tagFont(), t) / 2, y0 + 16, kGrey);  // caps y0+19..27
      continue;
    }
    const BatteryView& b = m.batteries[j];
    const uint16_t col = batteryColor(b);
    hits.push_back({0, y0, 320, 50, Action::OpenDetail, j});

    g.drawRoundRect(kBoxX, y0 + 8, kBoxW, 32, 4, col);
    const std::string name = fitText(g, smallFont(), b.entry.name, kBoxW - 8);
    text(g, smallFont(), name, kBoxX + (kBoxW - textW(g, smallFont(), name)) / 2, y0 + 13, kText);  // caps y0+18..28

    if (linkDown(b)) {
      dashedRect(g, kBatX, y0 + 8, kRight - kBatX, 32, kGrey);
      const std::string t = linkDownText(b);
      text(g, smallFont(), t, kBatX + (kRight - kBatX - textW(g, smallFont(), t)) / 2, y0 + 13, kGrey);
      continue;
    }

    const int lit = litCells(b);
    battery(g, kBatX, y0 + 12, kBatW, 24, false, view::kBatterySegments, lit, col, pulseCell(b), pulseLevelOf(m),
            pulses);

    // SOC right-aligned at kSocRight: valueFont digits in kText, % in the battery colour on their baseline.
    const int pctW = textW(g, smallFont(), "%");
    const std::string s = fmt("%d", b.reading.soc_pct);
    const int socX = kSocRight - pctW - 2 - textW(g, valueFont(), s);
    // The direction mark centred between the battery and the digits, on their rows: y0+18..28 (halo y0+16..30). Up
    // to 99 % that leaves at least 7 px on each side; 100 % leaves 21 px for the 14 px mark: 3 px after the nub and
    // 4 px before the digits. Drawn before them so their edges blend over its halo.
    directionMark(g, b, m.blinkOn, (kBatEnd + socX) / 2, y0 + 18, kMarkW, kMarkH);
    text(g, valueFont(), s, socX, y0 + 31 - kValueBase, kText);
    text(g, smallFont(), "%", kSocRight - pctW, y0 + 31 - kSmallBase, col);

    // Right column, right-aligned: signed power, then "CHG · 26°C" (the temperature red while TEMP is active).
    // A label too wide to clear the SOC drops the spaces around its dot.
    const bool noPower = std::fabs(b.reading.power_w) < 0.05f;  // no "-0.0W"
    const std::string p = fmt(noPower ? "%.1fW" : "%+.1fW", noPower ? 0.0f : b.reading.power_w);
    text(g, smallFont(), p, kRight - textW(g, smallFont(), p), y0 + 5, kText);
    const Value tv = values(b, u)[3];
    const std::string temp = valueWord(tv);
    const std::string state = view::lookLabel(lookOf(b), b.alerts);
    std::string head = state + kDot;
    if (textW(g, smallFont(), head + temp) > kRight - kSocRight - 5) head = state + "\xC2\xB7";
    int x = kRight - textW(g, smallFont(), head + temp);
    x += text(g, smallFont(), head, x, y0 + 23, kLabel);
    text(g, smallFont(), temp, x, y0 + 23, tv.col == kRed ? kRed : kLabel);
  }
}

}  // namespace

void drawView(lgfx::LovyanGFX& g, std::vector<Hit>& hits, std::vector<PulseCell>& pulses, const Model& m) {
  const int n = static_cast<int>(m.batteries.size());
  if (n == 0) return drawEmpty(g, hits);
  const int idx = view::shownBattery(m.view, n);
  if (idx >= 0) return m.cellsPage ? drawCells(g, hits, m, idx) : drawSingle(g, hits, pulses, m, idx);
  if (n == 2) return drawPair2(g, hits, pulses, m);
  drawGrid(g, hits, pulses, m);
}

void drawPulse(lgfx::LovyanGFX& g, const std::vector<PulseCell>& pulses, const Model& m) {
  for (const PulseCell& c : pulses) drawPulseCell(g, c, pulseLevelOf(m));
}

}  // namespace bms::ui::neon
