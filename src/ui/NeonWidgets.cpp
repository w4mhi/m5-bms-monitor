// Text, glow and outline widgets shared by the Neon views (NeonViews.cpp).
#include <algorithm>
#include "core/Color565.h"
#include "ui/Chrome.h"
#include "ui/Neon.h"

namespace bms::ui::neon {

namespace {

constexpr int kPillH = 19;     // smallFont() caps (11 rows) with 3 px above and below inside the outline
constexpr int kPillPad = 8;    // outline to glyph, text to outline
constexpr int kGlyphW = 7;
constexpr int kGlyphGap = 5;   // glyph to text
constexpr int kSmallCapTop = 5;  // smallFont(): caps start 5 rows below the text top

uint16_t halo(uint16_t col) { return blend565(col, kBg, 160); }

// One cell of a battery icon: a rounded rect in c (radius 2, less on a thin cell); a lit one (`on`) has a 1 px
// highlight blend565(c, kText, 80) on its top and left edges.
void batteryCell(lgfx::LovyanGFX& g, int x, int y, int w, int h, uint16_t c, bool on) {
  g.fillRoundRect(x, y, w, h, std::min({2, w / 2, h / 2}), c);
  if (!on) return;
  const uint16_t hi = blend565(c, kText, 80);
  if (w > 4) g.drawFastHLine(x + 2, y, w - 4, hi);
  if (h > 4) g.drawFastVLine(x, y + 2, h - 4, hi);
}

}  // namespace

int textW(lgfx::LovyanGFX& g, const lgfx::IFont* f, const std::string& s) {
  g.setFont(f);
  g.setTextSize(1);
  return g.textWidth(s.c_str());
}

int text(lgfx::LovyanGFX& g, const lgfx::IFont* f, const std::string& s, int x, int top, uint16_t col) {
  g.setFont(f);
  g.setTextSize(1);
  g.setTextColor(col);  // no background colour: smooth glyph edges blend with what is drawn already
  g.setTextDatum(top_left);
  g.drawString(s.c_str(), x, top);
  return g.textWidth(s.c_str());
}

int glowText(lgfx::LovyanGFX& g, const lgfx::IFont* f, const std::string& s, int x, int top, uint16_t col) {
  static constexpr int8_t kOffsets[8][2] = {{-2, 0}, {2, 0}, {0, -2}, {0, 2}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
  const uint16_t h = halo(col);
  for (const auto& o : kOffsets) text(g, f, s, x + o[0], top + o[1], h);
  return text(g, f, s, x, top, col);
}

void glowFrame(lgfx::LovyanGFX& g, int x, int y, int w, int h, int r, uint16_t col) {
  // Filled rounded rects, outermost first: concentric drawRoundRect outlines leave gaps on the diagonals.
  // The inside is left in kBg.
  g.fillRoundRect(x - 2, y - 2, w + 4, h + 4, r + 2, halo(col));
  g.fillRoundRect(x, y, w, h, r, col);
  if (w > 4 && h > 4) g.fillRoundRect(x + 2, y + 2, w - 4, h - 4, std::max(0, r - 2), kBg);
}

int pillW(lgfx::LovyanGFX& g, view::Look, const std::string& s) {
  return kPillPad + kGlyphW + kGlyphGap + textW(g, smallFont(), s) + kPillPad;
}

int pill(lgfx::LovyanGFX& g, int x, int y, view::Look l, const std::string& s, uint16_t col) {
  const int w = pillW(g, l, s);
  constexpr int kMid = kPillH / 2;
  g.drawRoundRect(x, y, w, kPillH, kMid, col);
  glyph(g, l, x + kPillPad, y + kMid, col);
  text(g, smallFont(), s, x + kPillPad + kGlyphW + kGlyphGap, y + kMid - 5 - kSmallCapTop, col);
  return w;
}

void glyph(lgfx::LovyanGFX& g, view::Look l, int x, int yMid, uint16_t col) { chrome::glyph(g, l, x, yMid, col); }

void battery(lgfx::LovyanGFX& g, int x, int y, int w, int h, bool vertical, int segments, int lit, uint16_t col,
             int pulseSeg, int pulse, std::vector<PulseCell>& pulses) {
  // The nub's halo goes first so the body's halo and outline cover its foot; the nub itself overlaps the outline.
  constexpr int kNub = 6;
  int nx, ny, nw, nh;
  if (vertical) {
    nw = w / 3, nh = kNub + 2, nx = x + (w - nw) / 2, ny = y - kNub;
  } else {
    nw = kNub + 2, nh = h / 3, nx = x + w - 2, ny = y + (h - nh) / 2;
  }
  g.fillRoundRect(nx - 2, ny - 2, nw + 4, nh + 4, 4, halo(col));
  glowFrame(g, x, y, w, h, 4, col);
  g.fillRoundRect(nx, ny, nw, nh, 2, col);

  constexpr int kInset = 2 + 3, kGap = 3;  // the 2 px outline, then 3 px padding
  const int ix = x + kInset, iy = y + kInset, iw = w - 2 * kInset, ih = h - 2 * kInset;
  const int len = vertical ? ih : iw;
  if (segments <= 0 || iw <= 0 || ih <= 0 || len < segments * (kGap + 1)) return;
  for (int i = 0; i < segments; i++) {
    // Cell i spans [a, b) along the battery: 3 px gaps, the rounding spread over the cells.
    const int a = i * (len + kGap) / segments, b = (i + 1) * (len + kGap) / segments - kGap;
    const int sx = vertical ? ix : ix + a, sw = vertical ? iw : b - a;
    const int sy = vertical ? iy + ih - b : iy, sh = vertical ? b - a : ih;
    if (i == pulseSeg) {
      const PulseCell cell{sx, sy, sw, sh, col};
      drawPulseCell(g, cell, pulse);
      pulses.push_back(cell);
    } else {
      const bool on = i < lit;
      batteryCell(g, sx, sy, sw, sh, on ? col : kTrack, on);
    }
  }
}

void drawPulseCell(lgfx::LovyanGFX& g, const PulseCell& cell, int level) {
  batteryCell(g, cell.x, cell.y, cell.w, cell.h, blend565(kTrack, cell.col, level), false);
}

void directionMark(lgfx::LovyanGFX& g, const BatteryView& b, bool blinkOn, int cx, int top, int w, int h) {
  const view::Mark mark = markOf(b);
  if (!view::markShown(mark, blinkOn)) return;
  const bool up = mark == view::Mark::Up;
  const uint16_t col = batteryColor(b);
  // The halo is deliberately a larger triangle (the spec's shape), not an offset outline: 1-2 px beside the slopes.
  fillMark(g, up, cx, top - 2, w + 6, h + 4, halo(col));  // same centre, so 3 px wider on each side
  fillMark(g, up, cx, top, w, h, col);
}

}  // namespace bms::ui::neon
