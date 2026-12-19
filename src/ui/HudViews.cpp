#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <string>
#include "core/TextFormat.h"
#include "ui/Hud.h"

namespace bms::ui::hud {

namespace {

// Bottom line of a 2-battery panel: "FULL IN 3h 05m" (label part dim), or "NO LINK · 12 MIN AGO".
// A long age first tightens the spacing and the dot gap, and only then loses its " AGO".
void estimateLine(lgfx::LovyanGFX& g, const BatteryView& b, int cx, int top, int maxW) {
  if (!b.stale && !b.hasReading) {
    text(g, kSmall, "--", cx - textW(g, kSmall, "--") / 2, top, kGrey);
    return;
  }
  if (b.stale) {
    const std::string head = "NO LINK";
    std::string age = b.hasReading ? upper(ageText(b.ageS)) : "";
    int extra = 1, sep = kSepW;
    const auto lineW = [&] {
      return textW(g, kSmall, head, extra) + (age.empty() ? 0 : sep + textW(g, kSmall, age, extra));
    };
    if (lineW() > maxW) extra = 0;
    if (lineW() > maxW) sep = kSepW - 4;
    if (lineW() > maxW && age.size() > 4 && age.compare(age.size() - 4, 4, " AGO") == 0) {
      age.erase(age.size() - 4);  // "12 MIN AGO" -> "12 MIN"
      sep = kSepW;
    }
    int x = cx - lineW() / 2;
    x += text(g, kSmall, head, x, top, kGrey, extra);
    if (!age.empty()) {
      sepDot(g, x, top + 7, kGrey, sep);
      text(g, kSmall, age, x + sep, top, kGrey, extra);
    }
    return;
  }
  const std::string t = view::estimateText(view::estimate(b.reading));
  const size_t split = t.find_first_of("0123456789>");
  const std::string head = t.substr(0, split);
  const std::string tail = split == std::string::npos ? "" : t.substr(split);
  constexpr int kExtra = 1;
  const int headW = textW(g, kSmall, head, kExtra);
  const int w = headW + (tail.empty() ? 0 : kExtra + textW(g, kSmall, tail, kExtra));
  const int x = cx - w / 2;
  text(g, kSmall, head, x, top, kLabel, kExtra);
  if (!tail.empty()) text(g, kSmall, tail, x + headW + kExtra, top, kText, kExtra);
}

void drawEmpty(lgfx::LovyanGFX& g, std::vector<Hit>& hits) {
  dashedRect(g, 30, 70, 260, 90, kCyanDim);
  const std::string a = "NO BATTERIES PAIRED", b = "TAP TO PAIR";
  text(g, kSmall, a, 160 - textW(g, kSmall, a, 1) / 2, 94, kText, 1);
  text(g, kSmall, b, 160 - textW(g, kSmall, b, 2) / 2, 120, kCyan, 2);
  hits.push_back({0, kContentTop, 320, kContentBottom - kContentTop + 1, Action::OpenPair, 0});
}

// One panel of the 2-battery overview.
void drawPanel(lgfx::LovyanGFX& g, const Model& m, const BatteryView& b, int x, int y, int w, int h) {
  const view::Look l = lookOf(b);
  const uint16_t col = batteryColor(b);
  const BatteryReading& r = b.reading;
  const bool down = linkDown(b);
  const uint16_t valCol = down ? kGrey : kText;
  g.drawRect(x, y, w, h, kCyanDim);
  brackets(g, x, y, w, h, col);

  titleRow(g, b, l, x + 8, x + w - 8, y + 5);
  infoLine(g, b, x + 8, y + 21, false);

  const int cx = x + w / 2, cy = y + 92;
  constexpr int kR = 48, kThick = 7;
  gauge(g, cx, cy, kR, kThick, b.hasReading ? r.soc_pct : 0, col);
  static const NumStyle kSoc[] = {{kNum32, 1.0f, 24}, {kNum24, 1.25f, 21}, {kNum24, 1.0f, 17}};
  socInGauge(g, cx, cy, -2, kR - kThick - 2, kSoc, 3, b, valCol, col);
  directionMark(g, b, m.blinkOn, cx, cy + 23, 18, 12);  // in the gauge's opening, between the % and V / A

  const std::array<Value, 4> rows = valueRows(b, unitOf(m));
  for (int row = 0; row < 2; row++) {
    const int top = y + 140 + row * 18;
    drawValue(g, rows[row * 2], x + 8, top);
    drawValue(g, rows[row * 2 + 1], x + w - 8 - valueW(g, rows[row * 2 + 1]), top);
  }
  estimateLine(g, b, cx, y + 178, w - 10);
}

void drawPair2(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m) {
  constexpr int kW = 156, kH = 200;
  for (int i = 0; i < 2; i++) {
    const int x = 2 + i * 160;
    drawPanel(g, m, m.batteries[i], x, kContentTop, kW, kH);
    hits.push_back({x, kContentTop, kW, kH, Action::OpenDetail, i});
  }
}

// Bottom line of a grid panel, centred on cx: "55.8W · 25°C · 3h05m" in kLabel. A wide line narrows its dot
// gaps, then rounds the power to whole watts ("1280W · 113°F" under load in °F), and only then drops to Font0.
// A stale panel shows the age of its reading instead, a waiting one "--".
void gridLine(lgfx::LovyanGFX& g, const BatteryView& b, const std::array<Value, 4>& v, int cx, int top, int maxW) {
  if (linkDown(b)) {
    const std::string s = !b.stale ? "--" : (b.hasReading ? upper(ageText(b.ageS)) : "NO READING");
    text(g, kSmall, s, cx - textW(g, kSmall, s) / 2, top, kGrey);
    return;
  }
  const Value& t = v[3];
  const std::string est = view::estimateShort(view::estimate(b.reading));
  constexpr int kRing = 6;  // the degree ring with its gaps, between the temperature and its unit
  struct Fit {
    const lgfx::IFont* font;
    int sep;
    bool wholeWatts;
  };
  static const Fit kFits[] = {
      {kSmall, kSepW, false}, {kSmall, kSepW - 4, false}, {kSmall, kSepW - 4, true}, {kTiny, kSepW - 2, true}};
  for (const Fit& fit : kFits) {
    const lgfx::IFont* f = fit.font;
    const std::string watts = fit.wholeWatts ? fmt("%.0fW", std::fabs(b.reading.power_w)) : v[2].num + v[2].unit;
    const int w = textW(g, f, watts) + fit.sep + textW(g, f, t.num) + kRing + textW(g, f, t.unit) + fit.sep +
                  textW(g, f, est);
    if (w > maxW && &fit != std::end(kFits) - 1) continue;  // the last fit is drawn whatever its width
    const bool small = f == kSmall;
    const int y = small ? top : top + 3;   // Font0 caps (rows 0..6) centred on the kSmall caps (rows 2..11)
    const int capTop = small ? y + 2 : y;  // the degree ring starts on the cap line
    const int mid = small ? y + 7 : y + 4;  // the separator dots sit mid-cap
    int x = cx - w / 2;
    x += text(g, f, watts, x, y, kLabel);
    sepDot(g, x, mid, kLabel, fit.sep);
    x += fit.sep;
    x += text(g, f, t.num, x, y, kLabel);
    degree(g, x + 1, capTop, kLabel);
    x += kRing;
    x += text(g, f, t.unit, x, y, kLabel);
    sepDot(g, x, mid, kLabel, fit.sep);
    text(g, f, est, x + fit.sep, y, kLabel);
    return;
  }
}

// One panel of the 3-4 battery grid: the title row, the SOC beside V and A, a 12-segment bar and the bottom line.
void drawGridPanel(lgfx::LovyanGFX& g, const Model& m, const BatteryView& b, int x, int y, int w, int h) {
  const view::Look l = lookOf(b);
  const uint16_t col = batteryColor(b);
  const std::array<Value, 4> v = valueRows(b, unitOf(m));
  g.drawRect(x, y, w, h, kCyanDim);
  brackets(g, x, y, w, h, col);
  titleRow(g, b, l, x + 8, x + w - 8, y + 5);

  // V and A right-aligned, caps on rows y+28..37 and y+44..53. The SOC takes the largest style that fits to their
  // left, its digits centred on the same rows (ink y+28..52 at Orbitron 32; the ink's centre is row y+40 in every
  // style, to half a pixel). With a direction mark the fit also leaves room for it: a 6 px gap, the 14 px mark, and
  // 4 px before V and A (the spec's minimum: with 6 px most values would drop to the smallest style).
  const int right = x + w - 8;
  const int valuesX = right - std::max(valueW(g, v[0]), valueW(g, v[1]));
  drawValue(g, v[0], right - valueW(g, v[0]), y + 26);
  drawValue(g, v[1], right - valueW(g, v[1]), y + 42);
  constexpr int kMarkW = 14, kMarkH = 11, kGap = 6, kValuesGap = 4;
  const bool marked = markOf(b) != view::Mark::None;
  const int room = valuesX - (x + 8) - (marked ? kGap + kMarkW + kValuesGap : kGap);
  static const NumStyle kSoc[] = {{kNum32, 1.0f, 24}, {kNum24, 1.25f, 21}, {kNum24, 1.0f, 17}};
  for (const NumStyle& st : kSoc) {
    if (socW(g, st, b) > room && &st != std::end(kSoc) - 1) continue;
    const int socRight = x + 8 + socAt(g, st, b, x + 8, y + 41 + (st.digitH + 1) / 2, linkDown(b) ? kGrey : kText, col);
    // 6 px after the %; centred between it and V / A when even the smallest % leaves less room (e.g. 100% at 10 A).
    const int markX = socRight + std::min(kGap, (valuesX - socRight - kMarkW) / 2);
    directionMark(g, b, m.blinkOn, markX + kMarkW / 2, y + 40 - kMarkH / 2, kMarkW, kMarkH);
    break;
  }

  // 12 segments of 9 px with 3 px gaps: 141 px, flush with the text margins.
  segBar(g, x + 8, y + 64, w - 15, 8, 12, b.hasReading ? view::litSegments(b.reading.soc_pct, 12) : 0, col, kCyanDim,
         3);
  gridLine(g, b, v, x + w / 2, y + 80, w - 16);
}

void drawEmptySlot(lgfx::LovyanGFX& g, int x, int y, int w, int h) {
  dashedRect(g, x, y, w, h, kGrey);
  const std::string t = "EMPTY SLOT";
  text(g, kSmall, t, x + (w - textW(g, kSmall, t, 3)) / 2, y + h / 2 - 7, kLabel, 3);
}

// 3-4 batteries: a 2x2 grid of 156x99 panels. The second row ends at y 220, above the button bar.
void drawGrid(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m) {
  constexpr int kW = 156, kH = 99;
  const int n = std::min<int>(static_cast<int>(m.batteries.size()), kMaxBatteries);
  for (int i = 0; i < kMaxBatteries; i++) {
    const int x = 2 + (i % 2) * 160, y = kContentTop + (i / 2) * 102;
    if (i >= n) {
      drawEmptySlot(g, x, y, kW, kH);
      continue;
    }
    drawGridPanel(g, m, m.batteries[i], x, y, kW, kH);
    hits.push_back({x, y, kW, kH, Action::OpenDetail, i});
  }
}

void drawSingle(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m, int idx) {
  const BatteryView& b = m.batteries[idx];
  const BatteryReading& r = b.reading;
  const uint16_t col = batteryColor(b);
  const bool k = b.hasReading;
  const uint16_t valCol = linkDown(b) ? kGrey : kText;
  brackets(g, 0, kContentTop, 320, kContentBottom - kContentTop, col);

  // Left: gauge with SOC, then the name and info line.
  constexpr int cx = 80, cy = 96, kR = 66, kThick = 8;
  gauge(g, cx, cy, kR, kThick, k ? r.soc_pct : 0, col);
  static const NumStyle kSoc[] = {{kNum32, 1.5f, 36}, {kNum32, 1.25f, 30}, {kNum32, 1.0f, 24}};
  socInGauge(g, cx, cy, -2, kR - kThick - 3, kSoc, 3, b, valCol, col);
  text(g, kTiny, "SOC", cx - textW(g, kTiny, "SOC", 3) / 2, cy + 24, kLabel, 3);
  directionMark(g, b, m.blinkOn, cx, cy + 38, 18, 12);  // y 134..145: under "SOC" (caps to 126), above the name (154)
  hits.push_back({cx - kR, kContentTop + 6, 2 * kR, 124, Action::ToggleCells, 0});

  constexpr int kNameMax = 150;
  const int nameW = numW(g, kNum24, 1.0f, b.entry.name);
  if (nameW <= kNameMax) {
    num(g, kNum24, 1.0f, b.entry.name, cx - nameW / 2, 172, kText);
  } else {
    const std::string s = fitText(g, kSmall, b.entry.name, kNameMax, 1);
    text(g, kSmall, s, cx - textW(g, kSmall, s, 1) / 2, 160, kText, 1);
  }
  infoLine(g, b, cx, 178, true);

  // Right: label/value rows behind cyan accent rules.
  static const char* const kLabels[] = {"VOLTAGE", "CURRENT", "POWER", "TEMP"};
  const std::array<Value, 4> rows = valueRows(b, unitOf(m));
  for (int row = 0; row < 4; row++) {
    const int top = 24 + 42 * row, base = top + 27;
    g.fillRect(164, top, 2, base - top, kCyan);
    text(g, kTiny, kLabels[row], 172, top, kLabel, 2);
    int x = 172 + num(g, kNum24, 1.0f, rows[row].num, 172, base, rows[row].col) + 4;
    if (rows[row].degree) {
      degree(g, x, base - 10, kLabel);
      x += 7;
    }
    text(g, kSmall, rows[row].unit, x, base - 12, kLabel);
  }

  // Bottom: time to full / left (or the state), and a 20-segment SOC bar. A stale battery shows NO LINK with the
  // age of its reading, or NO READING when no poll has worked since boot.
  const view::Estimate e = view::estimate(r);
  const bool toFull = e.kind == view::Estimate::Kind::Full && e.minutes > 0;  // 0 min: clockText says FULL
  const char* line1 = "STATE";
  const char* line2 = "";
  if (b.stale) {
    line1 = "NO LINK";
  } else if (k && (toFull || e.kind == view::Estimate::Kind::Left)) {
    line1 = "TIME";
    line2 = toFull ? "TO FULL" : "LEFT";
  }
  if (*line2) {
    text(g, kTiny, line1, 6, 199, kLabel, 1);
    text(g, kTiny, line2, 6, 209, kLabel, 1);
  } else {
    text(g, kTiny, line1, 6, 204, b.stale ? kGrey : kLabel, 1);
  }
  if (b.stale) text(g, kSmall, k ? upper(ageText(b.ageS)) : "NO READING", 60, 202, kGrey);
  else num(g, kNum24, 1.0f, k ? view::clockText(e) : "--", 60, 217, valCol);
  segBar(g, 156, 205, 160, 10, 20, k ? view::litSegments(r.soc_pct, 20) : 0, col, kCyanDim, 2);
}

void drawCells(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m, int idx) {
  const BatteryView& b = m.batteries[idx];
  const BatteryReading& r = b.reading;
  const bool down = linkDown(b);
  const bool k = b.hasReading;
  const uint16_t valCol = down ? kGrey : kText;
  const TempUnit u = unitOf(m);
  const std::string unit(1, view::unitLetter(u));
  brackets(g, 0, kContentTop, 320, kContentBottom - kContentTop, batteryColor(b));
  hits.push_back({0, kContentTop, 210, 196 - kContentTop, Action::ToggleCells, 0});

  // Title: NAME · CELLS, then the direction mark 8 px after it, centred on the caps (rows 26..35). A long name is
  // cut shorter to make room for the mark.
  constexpr int kMarkW = 14, kMarkH = 11, kMarkGap = 8;
  const bool marked = markOf(b) != view::Mark::None;
  const int titleW = textW(g, kSmall, "CELLS", 1) + kSepW + (marked ? kMarkGap + kMarkW : 0);
  const std::string name = fitText(g, kSmall, b.entry.name, 300 - titleW, 1);
  const int nx = 8 + text(g, kSmall, name, 8, 24, kText, 1);
  sepDot(g, nx, 24 + 7, kLabel);
  const int tx = nx + kSepW + text(g, kSmall, "CELLS", nx + kSepW, 24, kLabel, 1);
  directionMark(g, b, m.blinkOn, tx + kMarkGap + kMarkW / 2, 25, kMarkW, kMarkH);

  // Left: one row per cell, up to 8 per column. The bar spans the cell_low_v..cell_high_v alert limits.
  const int n = k ? std::min<int>(r.cell_count, kMaxCells) : 0;
  if (n == 0) {
    text(g, kSmall, k ? "NO CELL DATA" : "NO READING YET", 8, 60, kGrey, 1);
  } else {
    const AlertLimits lim = m.settings ? m.settings->alerts : AlertLimits{};
    const int lo = static_cast<int>(std::lround(lim.cell_low_v * 1000.0f));
    const int hi = static_cast<int>(std::lround(lim.cell_high_v * 1000.0f));
    const int cols = n > 8 ? 2 : 1;
    const int rows = (n + cols - 1) / cols;
    const int pitch = std::min(30, 126 / rows);
    // kMaxCells is 24: up to 16 cells (8 rows) the pitch is 15+ and kSmall fits; 17-24 cells need 9-12 rows at
    // a 10-14 px pitch, where only Font0 does.
    const lgfx::IFont* f = pitch >= 14 ? kSmall : kTiny;
    const int colW = cols == 1 ? 200 : 100;
    const int segs = cols == 1 ? 14 : 5;
    const int numX = 28, barX = cols == 1 ? 82 : 72;
    const int barW = cols == 1 ? 110 : 24;
    for (int i = 0; i < n; i++) {
      const int x = 8 + (i / rows) * colW, top = 44 + (i % rows) * pitch;
      const int mv = r.cells_mv[i];
      const bool out = mv < lo || mv > hi;
      int lit = hi > lo ? static_cast<int>(std::lround(static_cast<float>(mv - lo) * segs / (hi - lo))) : 0;
      lit = std::max(out ? 1 : 0, std::min(segs, lit));
      text(g, f, fmt("C%d", i + 1), x, top, kLabel);
      text(g, f, fmt("%.3f", mv / 1000.0f), x + numX, top, out && !down ? kRed : valCol);
      segBar(g, x + barX, f == kSmall ? top + 3 : top, barW, f == kSmall ? 8 : 6, segs, lit,
             down ? kGrey : (out ? kRed : kGreen), kCyanDim, cols == 1 ? 2 : 1);
    }
  }

  // Right: temperatures two per row, then capacity.
  g.drawFastVLine(208, 44, 120, kCyanDim);
  static const char* const kTempNames[] = {"T1", "T2", "T3", "T4", "MOS", "AMB"};
  static const int kTempIdx[] = {0, 1, 2, 3, 5, 4};  // temps_c holds T1..T4, ambient, MOS
  for (int t = 0; t < 6; t++) {
    const int x = 216 + (t % 2) * 52, top = 44 + (t / 2) * 30;
    text(g, kTiny, kTempNames[t], x, top, kLabel, 1);
    if (!k) {
      text(g, kSmall, "--", x, top + 9, kGrey);
      continue;
    }
    const int w = text(g, kSmall, std::to_string(view::toUnit(r.temps_c[kTempIdx[t]], u)), x, top + 9, valCol);
    degree(g, x + w + 2, top + 11, kLabel);
    text(g, kSmall, unit, x + w + 9, top + 9, kLabel);
  }
  text(g, kTiny, "CAPACITY AH", 216, 134, kLabel, 1);
  const char* ahFmt = r.full_ah >= 100.0f ? "%.1f/%.1f" : "%.2f/%.2f";
  text(g, kSmall, k ? fmt(ahFmt, r.remaining_ah, r.full_ah) : "--", 216, 143, valCol);

  // Bottom: cell min/max/spread, cycles and health. Font0 labels sit on the same baseline as kSmall values.
  const auto stat = [&](int& x, int top, const char* label, const std::string& value, const char* unitText) {
    x += text(g, kTiny, label, x, top + 5, kLabel, 1) + 4;
    x += text(g, kSmall, k ? value : "--", x, top, valCol);
    if (k && *unitText) x += 3 + text(g, kSmall, unitText, x + 3, top, kLabel);
    x += 14;
  };
  const bool cells = k && r.cell_count > 0;
  int x = 8;
  stat(x, 174, "MIN", cells ? fmt("%.3f", r.cellMinMv() / 1000.0f) : "--", "");
  stat(x, 174, "MAX", cells ? fmt("%.3f", r.cellMaxMv() / 1000.0f) : "--", "");
  stat(x, 174, "SPREAD", cells ? std::to_string(r.cellSpreadMv()) : "--", cells ? "mV" : "");
  x = 8;
  stat(x, 198, "CYCLES", std::to_string(r.cycles), "");
  stat(x, 198, "SOH", fmt("%u%%", r.soh_pct), "");

  if (!m.demo) {  // demo batteries are not in the settings
    constexpr int bx = 232, by = 194, bw = 80, bh = 22;
    const uint16_t c = m.confirmRemove ? kRed : kLabel;
    const char* t = m.confirmRemove ? "CONFIRM" : "REMOVE";
    g.fillRect(bx, by, bw, bh, kPanel);
    g.drawRect(bx, by, bw, bh, c);
    text(g, kSmall, t, bx + (bw - textW(g, kSmall, t, 1)) / 2, by + 4, c, 1);
    hits.push_back({bx, by, bw, bh, Action::RemoveBattery, idx});  // last: wins over the ToggleCells area
  }
}

}  // namespace

void drawView(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m) {
  const int n = static_cast<int>(m.batteries.size());
  if (n == 0) return drawEmpty(g, hits);
  const int idx = view::shownBattery(m.view, n);
  if (idx >= 0) {
    if (m.cellsPage) return drawCells(g, hits, m, idx);
    return drawSingle(g, hits, m, idx);
  }
  if (n == 2) return drawPair2(g, hits, m);
  drawGrid(g, hits, m);
}

}  // namespace bms::ui::hud
