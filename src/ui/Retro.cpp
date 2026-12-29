// What the Core2's Matrix, Meter and Nixie themes share: header, bar, menus, empty state and the cells page.
#include "ui/Retro.h"
#include <algorithm>
#include <cmath>
#include "core/TextFormat.h"

namespace bms::ui::retro {

RetroRenderer::RetroRenderer(const Look& k, const setup::Style& setupStyle)
    : k_(k),
      // bg, panel, button, buttonEdge, text, muted, accent, ok, warn, alert, stale
      palette_{k.bg,    k.card, k.card,       k.edge,       k.text, k.label, k.accent, k.green, k.amber,
               k.red,   k.grey, k.small.font, k.small.font, true,   k.tag.font},
      // font, barFont, barExtra, text, label, accent, barText, rule, ruleAccent, ruleY, barLine, barLineY, levels
      chrome_{k.small.font, k.small.font, k.dots ? 0 : 2, k.text, k.label, k.accent, k.label, k.edge, k.edge, 18, k.edge, 221,
              k.green,      k.amber,      k.red,          k.grey},
      setup_(setupStyle) {}

int RetroRenderer::width(lgfx::LovyanGFX& g, const Face& f, const std::string& s) {
  g.setFont(f.font);
  g.setTextSize(1);
  return g.textWidth(s.c_str());
}

int RetroRenderer::text(lgfx::LovyanGFX& g, const Face& f, const std::string& s, int x, int capTop, uint16_t col, int align) {
  const int w = width(g, f, s);
  g.setTextColor(col);
  g.setTextDatum(top_left);
  g.drawString(s.c_str(), x - (align == 1 ? w / 2 : align == 2 ? w : 0), capTop - (f.base - f.cap));
  return w;
}

std::string RetroRenderer::fit(lgfx::LovyanGFX& g, const Face& f, const std::string& s, int maxW) {
  return bms::fitText(s, maxW, [&](const std::string& t) { return width(g, f, t); });
}

void RetroRenderer::card(lgfx::LovyanGFX& g, int x, int y, int w, int h) const {
  g.fillRoundRect(x, y, w, h, 6, k_.card);
  g.drawRoundRect(x, y, w, h, 6, k_.edge);
}

uint16_t RetroRenderer::colour(const BatteryView& b) const {
  if (linkDown(b)) return k_.grey;
  if (lookOf(b) == view::Look::Alert) return k_.red;
  return markOf(b) == view::Mark::Down ? k_.amber : k_.green;
}

std::string RetroRenderer::age(const BatteryView& b) { return b.hasReading ? chrome::upper(ageText(b.ageS)) : "NO READING"; }

std::string RetroRenderer::estimate(const BatteryView& b, bool label) {
  if (linkDown(b)) return "";
  const view::Estimate e = view::estimate(b.reading);
  if (e.kind != view::Estimate::Kind::Full && e.kind != view::Estimate::Kind::Left) return "";
  if (label) return e.kind == view::Estimate::Kind::Full ? "FULL IN" : "LEFT";
  return view::durationText(e.minutes, false);
}

void RetroRenderer::drawSetupScreen(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m) const {
  setup::draw(g, m.status.setup, setup_, kContentTop, kContentBottom);
  hits.push_back({0, kContentTop, 320, kContentBottom - kContentTop, Action::None, 0});
}

void RetroRenderer::drawView(lgfx::LovyanGFX& g, std::vector<Hit>& hits, std::vector<PulseCell>&, const Model& m) const {
  const int n = static_cast<int>(m.batteries.size()), h = kContentBottom - kContentTop;
  if (n == 0) {
    card(g, 24, 80, 272, 80);
    text(g, k_.small, "NO BATTERIES PAIRED", 160, 104, k_.text, 1);
    text(g, k_.small, "TAP TO PAIR", 160, 130, k_.accent, 1);
    hits.push_back({0, kContentTop, 320, h, Action::OpenPair, 0});
    return;
  }
  const int idx = view::shownBattery(m.view, n);
  if (idx >= 0) {
    if (m.cellsPage) return drawCells(g, hits, m, idx);
    drawSingle(g, m, m.batteries[idx]);
    hits.push_back({0, kContentTop, 320, h, Action::ToggleCells, 0});
    return;
  }
  if (n == 2) {
    drawPair(g, m);
    for (int i = 0; i < 2; i++) hits.push_back({i * 160, kContentTop, 160, h, Action::OpenDetail, i});
    return;
  }
  drawFour(g, m);
  for (int i = 0; i < std::min(n, kMaxBatteries); i++) {
    if (rows()) hits.push_back({0, 22 + 50 * i, 320, 50, Action::OpenDetail, i});
    else hits.push_back({i % 2 * 160, kContentTop + i / 2 * 100, 160, 100, Action::OpenDetail, i});
  }
}

// Every cell with its bar over the cell_low_v..cell_high_v limits; right of them the temperatures and the capacity;
// below, what the cells differ by, the health and the REMOVE button. A tap goes back to the single view.
void RetroRenderer::drawCells(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m, int idx) const {
  const BatteryView& b = m.batteries[idx];
  const BatteryReading& r = b.reading;
  const bool k = b.hasReading, down = linkDown(b);
  const uint16_t col = down ? k_.grey : k_.dots ? colour(b) : k_.text;
  hits.push_back({0, kContentTop, 320, kContentBottom - kContentTop, Action::ToggleCells, 0});
  text(g, k_.small, fit(g, k_.small, b.entry.name, 130) + " CELLS", 6, 26, k_.accent);

  const int n = k ? std::min<int>(r.cell_count, kMaxCells) : 0;
  if (n == 0) {
    text(g, k_.small, k ? "NO CELL DATA" : "NO READING YET", 6, 60, k_.grey);
  } else {
    const AlertLimits lim = m.settings ? m.settings->alerts : AlertLimits{};
    const int lo = std::lround(lim.cell_low_v * 1000), hi = std::lround(lim.cell_high_v * 1000);
    const int cols = n > 8 ? 2 : 1, rows = (n + cols - 1) / cols, pitch = std::min(28, 116 / rows), colW = 200 / cols;
    const Face& f = pitch >= 16 || k_.dots ? k_.small : k_.tag;
    const int numX = cols == 2 && k_.dots ? 0 : k_.dots ? 28 : 24;  // two columns of dots: no room for the names
    for (int i = 0; i < n; i++) {
      const int x = 6 + i / rows * colW, y = 48 + i % rows * pitch, mv = r.cells_mv[i];
      const bool out = mv < lo || mv > hi;
      if (numX > 0) text(g, f, fmt("C%d", i + 1), x, y, k_.label);
      text(g, f, fmt("%.3f", mv / 1000.0f), x + numX, y, out && !down ? k_.red : col);
      const int barX = numX + width(g, f, "8.888") + 8;  // the same for every cell
      const int barW = colW - 10 - barX;
      const float part = hi > lo ? std::max(0.0f, std::min(1.0f, static_cast<float>(mv - lo) / (hi - lo))) : 0;
      if (barW > 16) cellBar(g, b, x + barX, y + f.cap / 2, barW, part, down ? 0 : out ? 2 : 1);
    }
  }

  g.drawFastVLine(207, 26, 138, k_.edge);
  static const char* const kNames[] = {"T1", "T2", "T3", "T4", "MOS", "AMB"};
  static const int kIdx[] = {0, 1, 2, 3, 5, 4};  // temps_c holds T1..T4, ambient, MOS
  for (int t = 0; t < 6; t++) {
    const int x = 214 + t % 2 * 54, y = 26 + t / 2 * 36;
    text(g, k_.tag, kNames[t], x, y, k_.label);
    text(g, k_.small, k ? fmt("%d\xC2\xB0%c", view::toUnit(r.temps_c[kIdx[t]], m.unit), view::unitLetter(m.unit)) : "--", x, y + 16, col);
  }
  text(g, k_.tag, "CAPACITY", 214, 134, k_.label);
  std::string ah = k ? fmt("%.1f / %.1f Ah", r.remaining_ah, r.full_ah) : "--";
  if (width(g, k_.small, ah) > 102) ah = fmt("%.0f/%.0fAh", r.remaining_ah, r.full_ah);
  text(g, k_.small, ah, 214, 150, col);

  const bool cells = k && r.cell_count > 0;
  g.drawFastHLine(6, 172, 308, k_.edge);
  text(g, k_.small, cells ? fmt("%.3f - %.3f V", r.cellMinMv() / 1000.0f, r.cellMaxMv() / 1000.0f) : "--", 6, 180, col);
  text(g, k_.small, k ? fmt("SOH %u%%", r.soh_pct) : "SOH --", 314, 180, k_.label, 2);
  text(g, k_.small, cells ? fmt("DIFF %umV", r.cellSpreadMv()) : "DIFF --", 6, 202,
       !down && b.alerts.isActive(AlertKind::CellSpread) ? k_.red : col);
  text(g, k_.small, k ? fmt("CYC %u", static_cast<unsigned>(r.cycles)) : "CYC --", 126, 202, k_.label);
  if (!m.demo) {  // demo batteries are not in the settings
    constexpr int bx = 224, by = 197, bw = 90, bh = 22;
    const uint16_t c = m.confirmRemove ? k_.red : k_.label;
    g.fillRect(bx, by, bw, bh, k_.card);
    g.drawRect(bx, by, bw, bh, c);
    text(g, k_.small, m.confirmRemove ? "CONFIRM" : "REMOVE", bx + bw / 2, by + (bh - k_.small.cap) / 2, c, 1);
    hits.push_back({bx, by, bw, bh, Action::RemoveBattery, idx});  // last: wins over the ToggleCells area
  }
}

}  // namespace bms::ui::retro
