#include "ui/retro/Dots.h"
#include <M5Unified.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <vector>
#include "core/Color565.h"
#include "ui/retro/Psram.h"

namespace bms::ui::retro {

namespace {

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
  if (pitch == 2) return d = {255, 84, 84, 26};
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
  PsramVector<uint8_t> body, hot, glow;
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

int dotTextW(int pitch, const std::string& s) {
  const int n = plain(s).size();
  return n ? n * 6 * pitch - pitch : 0;
}

void dotChar(lgfx::LGFXBase& gfx, int p, char ch, int x, int y, uint16_t col) {
  const int n = p == 2 ? 2 : p - 1;  // dots 2 px apart have no free column: they fade into it
  const std::vector<uint8_t>& cover = dotCover(p);
  {
    const Glyph& dots = glyph(ch);
    for (int r = 0; r < 8; r++) {
      for (int c = 0; c < 5; c++) {
        if (!(dots.row[r] >> c & 1)) continue;
        const int dx = x + c * p, dy = y + r * p;
        for (int py = 0; py < n; py++) {
          for (int px = 0; px < n; px++) {
            const int a = cover[py * n + px];
            if (a > 250) gfx.drawPixel(dx + px, dy + py, col);
            else if (a > 8) gfx.drawPixel(dx + px, dy + py, blend565(gfx.readPixel(dx + px, dy + py), col, a));
          }
        }
      }
    }
  }
}

void dotText(lgfx::LovyanGFX& gfx, int pitch, const std::string& s, int x, int y, uint16_t col) {
  for (char ch : plain(s)) {
    dotChar(gfx, pitch, ch, x, y, col);
    x += 6 * pitch;
  }
}

// A panel of 5x7 LEDs `pitch` apart, showing one character. It is 5 * pitch + 2 * pad wide and 7 * pitch + 2 * pad high.
void ledPanel(lgfx::LovyanGFX& gfx, char ch, int x, int y, int pitch, int pad, uint16_t col, uint16_t unlit) {
  const Glyph& dots = glyph(ch);
  const Led& l = ledShape(pitch);
  gfx.fillRoundRect(x, y, 5 * pitch + 2 * pad, 7 * pitch + 2 * pad, std::min(6, pad + 1), 0x0861);
  const int side = 2 * l.reach + 1;
  for (int pass = 0; pass < 2; pass++) {  // the unlit ones first: the light of the others falls on them
    for (int i = 0; i < 35; i++) {
      const bool on = dots.row[i / 5] >> (i % 5) & 1;
      if (on != (pass == 1)) continue;
      const int cx = x + pad + i % 5 * pitch + pitch / 2, cy = y + pad + i / 5 * pitch + pitch / 2;
      for (int py = 0; py < side; py++) {
        for (int px = 0; px < side; px++) {
          const int at = py * side + px, body = l.body[at], a = on ? std::max(body, static_cast<int>(l.glow[at])) : body;
          if (a < 4) continue;
          const int sx = cx + px - l.reach, sy = cy + py - l.reach;
          const uint16_t c = on ? blend565(col, 0xFFFF, l.hot[at]) : blend565(unlit, 0xFFFF, l.hot[at] / 12);
          gfx.drawPixel(sx, sy, a > 250 ? c : blend565(gfx.readPixel(sx, sy), c, a));
        }
      }
    }
  }
}

// A bar of `segs` LEDs; a value above 0 lights at least one.
void ledBar(lgfx::LovyanGFX& gfx, int x, int y, int w, int h, int segs, float part, uint16_t col, uint16_t unlit) {
  const int gap = w / segs > 14 ? 6 : w / segs > 8 ? 3 : 2, lit = part <= 0 ? 0 : std::max(1, static_cast<int>(lroundf(part * segs)));
  for (int i = 0; i < segs; i++) {
    const int from = i * (w + gap) / segs, to = (i + 1) * (w + gap) / segs - gap;
    gfx.fillRoundRect(x + from, y, to - from, h, h < 10 ? 1 : 2, i < lit ? col : unlit);
  }
}

void DotFont::getDefaultMetric(lgfx::FontMetrics* m) const {
  m->width = m->x_advance = 6 * pitch;
  m->x_offset = m->y_offset = 0;
  m->height = 7 * pitch;
  m->y_advance = 8 * pitch;
  m->baseline = 7 * pitch;
}

bool DotFont::updateFontMetric(lgfx::FontMetrics* m, uint16_t) const {
  m->width = m->x_advance = 6 * pitch;
  m->x_offset = 0;
  return true;
}

size_t DotFont::drawChar(lgfx::LGFXBase* gfx, int32_t x, int32_t y, uint16_t c, const lgfx::TextStyle* style, lgfx::FontMetrics*,
                         int32_t&) const {
  const uint32_t rgb = style->fore_rgb888;
  const char ch = c < 0x80 ? static_cast<char>(c) : c == 0xB0 ? '\x01' : c == 0xB7 ? '\x02' : '?';
  dotChar(*gfx, pitch, ch, x, y, static_cast<uint16_t>((rgb >> 8 & 0xF800) | (rgb >> 5 & 0x07E0) | (rgb >> 3 & 0x001F)));
  return 6 * pitch;
}

}  // namespace bms::ui::retro
