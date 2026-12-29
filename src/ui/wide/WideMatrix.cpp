// Matrix on the Tab5: everything is written in 5x7 LED dots. Big digits sit on panels that show their unlit LEDs too.
// A battery's colour is what it does: green charging or idle, amber discharging, red with an alert.
#include <M5Unified.h>
#include <algorithm>
#include <cmath>
#include <map>
#include "core/Color565.h"
#include "core/TextFormat.h"
#include "ui/Chrome.h"
#include "ui/Ui.h"
#include "ui/wide/Style.h"
#include "ui/wide/WideUi.h"

namespace bms::ui::wide {

namespace {

constexpr int kMargin = 16;
constexpr int kPanelPad = 5, kPanelGap = 8;

struct Glyph {
  uint8_t row[8];  // bit 0 is the left column; the eighth row is for descenders
};

// The dots of a character: the library's 5x7 font, read back once from a small sprite.
const Glyph& glyph(char ch) {
  static std::map<char, Glyph> kept;
  const auto it = kept.find(ch);
  if (it != kept.end()) return it->second;
  Glyph g{};
  if (ch == '\x01') {  // degree
    g = {{0x06, 0x09, 0x09, 0x06}};
  } else if (ch == '\x02') {  // middle dot
    g = {{0, 0, 0, 0x04}};
  } else if (ch == '7') {  // the usual LED shape: a straight foot, where the library's slants all the way
    g = {{0x1F, 0x10, 0x08, 0x04, 0x02, 0x02, 0x02}};
  } else {
    M5Canvas c;
    c.setColorDepth(16);
    if (!c.createSprite(8, 8)) return kept[' '];
    c.fillScreen(TFT_BLACK);
    c.setFont(&fonts::Font0);
    c.setTextSize(1);
    c.setTextColor(TFT_WHITE);
    c.setTextDatum(top_left);
    c.drawString(std::string(1, ch).c_str(), 0, 0);
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < 5; x++)
        if (c.readPixel(x, y)) g.row[y] |= 1 << x;
  }
  return kept[ch] = g;
}

// UTF-8 to one byte per character.
std::string plain(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); i++) {
    const uint8_t c = s[i];
    if (c < 0x80) out += s[i];
    else if (c == 0xC2 && i + 1 < s.size()) out += static_cast<uint8_t>(s[++i]) == 0xB0 ? '\x01' : '\x02';
    else if (c >= 0xC0) out += '?';  // a battery's name may hold anything
  }
  return out;
}

// How much of each pixel a round dot covers, for dots `pitch` apart; one row and column of it stay free.
const std::vector<uint8_t>& dotCover(int pitch) {
  static std::map<int, std::vector<uint8_t>> kept;
  std::vector<uint8_t>& d = kept[pitch];
  if (!d.empty()) return d;
  const int n = pitch - 1;
  const float r = n / 2.0f;
  d.resize(n * n);
  for (int y = 0; y < n; y++) {
    for (int x = 0; x < n; x++) {
      int in = 0;
      for (int s = 0; s < 16; s++) {
        const float dx = x + (s % 4) / 4.0f + 0.125f - r, dy = y + (s / 4) / 4.0f + 0.125f - r;
        in += dx * dx + dy * dy <= r * r;
      }
      d[y * n + x] = std::min(255, in * 21);
    }
  }
  return d;
}

// One LED of a panel, by distance from its middle: its body, its bright middle and the light around it.
struct Led {
  int reach = 0;
  std::vector<uint8_t> body, hot, glow;
};
const Led& ledShape(int pitch) {
  static std::map<int, Led> kept;
  Led& l = kept[pitch];
  if (l.reach) return l;
  const float r = pitch * 0.41f, far = pitch * 0.85f;
  l.reach = static_cast<int>(far);
  for (int y = -l.reach; y <= l.reach; y++) {
    for (int x = -l.reach; x <= l.reach; x++) {
      const float d = sqrtf(x * x + y * y), h = std::max(0.0f, 1 - d / r), g = std::max(0.0f, 1 - (d - r) / (far - r));
      l.body.push_back(static_cast<uint8_t>(255 * std::max(0.0f, std::min(1.0f, r - d + 0.5f))));
      l.hot.push_back(static_cast<uint8_t>(120 * std::min(1.0f, h * 1.6f)));
      l.glow.push_back(static_cast<uint8_t>(d < r ? 0 : 70 * g * g));
    }
  }
  return l;
}

}  // namespace

int WideUi::dotTextW(const Font& f, const std::string& s) {
  const int n = plain(s).size();
  return n ? n * 6 * f.dots - f.dots : 0;
}

void WideUi::dotText(const Font& f, const std::string& s, int x, int y, uint16_t col) {
  const int p = f.dots, n = p - 1;
  const std::vector<uint8_t>& cover = dotCover(p);
  for (char ch : plain(s)) {
    const Glyph& g = glyph(ch);
    for (int r = 0; r < 8; r++) {
      for (int c = 0; c < 5; c++) {
        if (!(g.row[r] >> c & 1)) continue;
        const int dx = x + c * p, dy = y + r * p;
        for (int py = 0; py < n; py++) {
          for (int px = 0; px < n; px++) {
            const int a = cover[py * n + px];
            if (a > 250) gfx_->drawPixel(dx + px, dy + py, col);
            else if (a > 8) gfx_->drawPixel(dx + px, dy + py, blend565(gfx_->readPixel(dx + px, dy + py), col, a));
          }
        }
      }
    }
    x += 6 * p;
  }
}

uint16_t WideUi::matrixColour(const BatteryView& b) const {
  if (linkDown(b)) return skin_->grey;
  if (lookOf(b) == view::Look::Alert) return skin_->red;
  return markOf(b) == view::Mark::Down ? skin_->amber : skin_->green;
}

// A panel of 5x7 LEDs `pitch` apart, showing one character. It is 5 * pitch + 10 wide and 7 * pitch + 10 high.
void WideUi::ledPanel(char ch, int x, int y, int pitch, uint16_t col) {
  const Glyph& g = glyph(ch);
  const Led& l = ledShape(pitch);
  gfx_->fillRoundRect(x, y, 5 * pitch + 2 * kPanelPad, 7 * pitch + 2 * kPanelPad, 6, 0x0861);
  const int side = 2 * l.reach + 1;
  for (int pass = 0; pass < 2; pass++) {  // the unlit ones first: the light of the others falls on them
    for (int i = 0; i < 35; i++) {
      const bool on = g.row[i / 5] >> (i % 5) & 1;
      if (on != (pass == 1)) continue;
      const int cx = x + kPanelPad + i % 5 * pitch + pitch / 2, cy = y + kPanelPad + i / 5 * pitch + pitch / 2;
      for (int py = 0; py < side; py++) {
        for (int px = 0; px < side; px++) {
          const int at = py * side + px, body = l.body[at], a = on ? std::max(body, static_cast<int>(l.glow[at])) : body;
          if (a < 4) continue;
          const int sx = cx + px - l.reach, sy = cy + py - l.reach;
          const uint16_t c = on ? blend565(col, 0xFFFF, l.hot[at]) : blend565(skin_->track, 0xFFFF, l.hot[at] / 12);
          gfx_->drawPixel(sx, sy, a > 250 ? c : blend565(gfx_->readPixel(sx, sy), c, a));
        }
      }
    }
  }
}

// The charge on four panels: three digits and %.
void WideUi::chargePanels(const BatteryView& b, int x, int y, int pitch) {
  const std::string s = linkDown(b) ? " -- " : fmt("%3d%%", b.reading.soc_pct);
  for (int i = 0; i < 4; i++) ledPanel(s[i], x + i * (5 * pitch + 2 * kPanelPad + kPanelGap), y, pitch, matrixColour(b));
}

// A bar of `segs` LEDs; a value above 0 lights at least one.
void WideUi::ledBar(int x, int y, int w, int h, int segs, float part, uint16_t col) {
  const int gap = w / segs > 14 ? 6 : 3, lit = part <= 0 ? 0 : std::max(1, static_cast<int>(lroundf(part * segs)));
  for (int i = 0; i < segs; i++) {
    const int from = i * (w + gap) / segs, to = (i + 1) * (w + gap) / segs - gap;
    gfx_->fillRoundRect(x + from, y, to - from, h, 2, i < lit ? col : skin_->track);
  }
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
    ledBar(x, kTop + 262, w, 26, 24, down ? 0 : r.soc_pct / 100.0f, col);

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
    ledBar(kBarX, y + 22, 480, 41, 20, r.soc_pct / 100.0f, col);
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
  ledBar(x, y + 270, w, 26, 25, down ? 0 : r.soc_pct / 100.0f, col);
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
