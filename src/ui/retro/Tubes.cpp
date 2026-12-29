#include "ui/retro/Tubes.h"
#include <M5Unified.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <vector>
#include "core/Color565.h"
#include "ui/retro/Psram.h"

namespace bms::ui::retro {

namespace {

struct Rgb {
  float r, g, b;
};
constexpr Rgb kGlow{255, 70, 10}, kGlowRed{255, 12, 44};
constexpr Rgb kCore{255, 196, 124}, kCoreRed{255, 164, 164};

Rgb unpack(uint16_t c) {
  return {static_cast<float>((c >> 8) & 0xF8), static_cast<float>((c >> 3) & 0xFC), static_cast<float>((c << 3) & 0xF8)};
}

// To 16-bit colour with a little noise, which hides the steps in a dark gradient.
uint16_t pack(const Rgb& c, uint32_t& grain) {
  grain = grain * 1664525u + 1013904223u;
  const float n = (grain >> 24) / 256.0f;  // of one step; a colour that is exact already stays as it is
  const auto at = [n](float v, int step) { return static_cast<int>(std::max(0.0f, std::min(255.0f, v + n * step))); };
  return ((at(c.r, 8) & 0xF8) << 8) | ((at(c.g, 4) & 0xFC) << 3) | (at(c.b, 8) >> 3);
}

Rgb mix(const Rgb& a, const Rgb& b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
void add(Rgb& c, const Rgb& light, float k) { c.r += light.r * k, c.g += light.g * k, c.b += light.b * k; }

// How far a text covers each pixel of a w x h picture, 0..1.
using Mask = PsramVector<float>;

void blur(Mask& m, int w, int h, int radius) {
  std::vector<float> line(std::max(w, h));
  const auto pass = [&](int count, int step, int start) {
    float sum = 0;
    for (int i = 0; i < count; i++) line[i] = m[start + i * step];
    for (int i = -radius; i < count; i++) {
      if (i + radius < count) sum += line[i + radius];
      if (i - radius - 1 >= 0) sum -= line[i - radius - 1];
      if (i >= 0) m[start + i * step] = sum / (2 * radius + 1);
    }
  };
  for (int k = 0; k < 2; k++) {
    for (int y = 0; y < h; y++) pass(w, 1, y * w);
    for (int x = 0; x < w; x++) pass(h, w, x);
  }
}

// `s` drawn at (x, top); empty without memory.
Mask textMask(const lgfx::IFont* f, const std::string& s, int w, int h, int x, int top) {
  M5Canvas c;
  c.setColorDepth(16);
  c.setPsram(true);
  if (!c.createSprite(w, h)) return {};
  c.fillScreen(TFT_BLACK);
  c.setFont(f);
  c.setTextColor(TFT_WHITE);
  c.setTextDatum(top_left);
  c.drawString(s.c_str(), x, top);
  Mask m(static_cast<size_t>(w) * h);
  for (int y = 0; y < h; y++)
    for (int i = 0; i < w; i++) m[y * w + i] = ((c.readPixel(i, y) >> 5) & 63) / 63.0f;
  return m;
}

// One character with its ink centred on (cx, cy). A minus is the bar of the plus, as wide as it.
Mask glyphMask(const lgfx::IFont* f, char ch, int w, int h, int cx, int cy) {
  Mask m = textMask(f, std::string(1, ch == '-' ? '+' : ch), w, h, 4, 4);
  if (m.empty()) return m;
  int x0 = w, x1 = -1, y0 = h, y1 = -1;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      if (m[y * w + x] > 0.3f) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
  if (x1 < 0) return m;
  Mask out(m.size());
  const int mx = cx - (x0 + x1) / 2, my = cy - (y0 + y1) / 2, bar = std::max(1, (y1 - y0) / 20);
  for (int y = 0; y < h; y++) {
    if (ch == '-' && std::abs(y - (y0 + y1) / 2) > bar) continue;
    for (int x = 0; x < w; x++)
      if (x + mx >= 0 && x + mx < w && y + my >= 0 && y + my < h) out[(y + my) * w + x + mx] = m[y * w + x];
  }
  return out;
}

// Finished pictures of tubes and glowing texts, each on the plain colour behind it. Working one out takes up to
// tens of ms; the same few are shown again and again.
struct Tile {
  int w = 0, h = 0;
  PsramVector<uint16_t> px;
};
std::map<std::string, Tile> tiles;
Tile& tileFor(const std::string& key) {
  if (tiles.size() > 90 && !tiles.count(key)) tiles.clear();
  return tiles[key];
}
void show(lgfx::LovyanGFX& g, const Tile& t, int x, int y) {
  if (!t.px.empty()) g.pushImage(x, y, t.w, t.h, reinterpret_cast<const lgfx::rgb565_t*>(t.px.data()));
}

// Everything unlit in a tube: a digit's tube shows all the digits, one behind the other. Kept for each size.
const Mask& cathodes(const lgfx::IFont* f, char ch, bool digit, int w, int h, int cx, int cy) {
  static std::map<std::string, Mask> kept;
  Mask& m = kept[std::to_string(w) + "x" + std::to_string(h) + (digit ? '8' : ch)];
  if (!m.empty()) return m;
  if (!digit) return m = glyphMask(f, ch, w, h, cx, cy);
  static constexpr struct {
    char ch;
    float part;
  } kStack[] = {{'8', 0.85f}, {'4', 0.6f}, {'7', 0.5f}, {'3', 0.45f}, {'0', 0.4f}, {'2', 0.3f}};
  m.assign(static_cast<size_t>(w) * h, 0);
  for (const auto& s : kStack) {
    const Mask one = glyphMask(f, s.ch, w, h, cx, cy);
    for (size_t i = 0; i < one.size(); i++) m[i] = std::max(m[i], one[i] * s.part);
  }
  return m;
}

// Whether (x, y) is on a wire of a honeycomb with cells `size` wide.
bool onMesh(float x, float y, float size) {
  constexpr float kRow = 1.7320508f;
  x /= size, y /= size;
  const auto wrap = [](float v, float n) { return v - n * floorf(v / n) - n / 2; };
  const float ax = wrap(x, 1), ay = wrap(y, kRow), bx = wrap(x - 0.5f, 1), by = wrap(y - kRow / 2, kRow);
  const bool a = ax * ax + ay * ay < bx * bx + by * by;
  const float gx = std::fabs(a ? ax : bx), gy = std::fabs(a ? ay : by);
  return std::max(gx, gx * 0.5f + gy * 0.8660254f) > 0.5f - 0.55f / size;
}

}  // namespace

// Glowing text on the plain colour `bg`; align as in text(). Returns the text's width.
int glowText(lgfx::LovyanGFX& gfx, const lgfx::IFont* f, int base, int cap, const std::string& s, int x, int capTop, uint16_t bg, bool red,
             int align) {
  gfx.setFont(f);
  gfx.setTextSize(1);
  const int tw = gfx.textWidth(s.c_str()), kHalo = cap < 20 ? 7 : 14;
  Tile& t = tileFor("g" + std::to_string(cap) + "," + std::to_string(bg) + (red ? "r" : "o") + s);
  if (t.px.empty()) {
    const int w = tw + 2 * kHalo, h = cap + 2 * kHalo + 4;
    const Mask m = textMask(f, s, w, h, kHalo, kHalo - (base - cap));
    if (m.empty()) return tw;
    Mask near = m, wide = m;
    blur(near, w, h, cap < 20 ? 1 : 2);
    blur(wide, w, h, cap < 20 ? 2 : 5);
    t.w = w, t.h = h;
    t.px.resize(m.size());
    uint32_t grain = 77;
    for (size_t i = 0; i < m.size(); i++) {
      Rgb c = unpack(bg);
      add(c, red ? kGlowRed : kGlow, std::min(0.95f, near[i] * 0.7f + wide[i] * 1.05f));
      t.px[i] = pack(mix(c, red ? kCoreRed : kCore, m[i]), grain);
    }
  }
  show(gfx, t, x - (align == 1 ? tw / 2 : align == 2 ? tw : 0) - kHalo, capTop - kHalo);
  return tw;
}

// A tube, its glass w x h with the tip at the top, the top left at (x, y), its socket kBaseH below. `ch` glows when
// lit; without light the tube still shows its digits.
void tube(lgfx::LovyanGFX& gfx, const TubeKit& kit, const lgfx::IFont* f, int x, int y, int w, int h, char ch, bool lit, bool red,
          uint16_t bg) {
  const int kBaseH = kit.base, kTubeGap = kit.gap;
  Tile& t = tileFor("t" + std::to_string(w) + "x" + std::to_string(h) + ch + (lit ? red ? "r" : "o" : "-"));
  if (t.px.empty()) {
    const int tw = w + kTubeGap, th = h + kBaseH, off = kTubeGap / 2;
    const bool digit = ch >= '0' && ch <= '9';
    const int gx = off + w / 2, gy = h * 60 / 100;
    const Mask& ghost = cathodes(f, ch, digit, tw, th, gx, gy);
    const Mask core = lit ? glyphMask(f, ch, tw, th, gx, gy) : Mask(static_cast<size_t>(tw) * th);
    if (ghost.empty() || core.empty()) return;
    Mask near = core, wide = core;
    if (lit) {
      blur(near, tw, th, std::max(1, h / 60));
      blur(wide, tw, th, std::max(w < 36 ? 2 : 4, h / 11));
    }
    t.w = tw, t.h = th;
    t.px.resize(core.size());
    uint32_t grain = 1234;
    const float r = w / 2.0f, tip = std::max(6.0f, h * 0.08f), tipW = std::max(2.5f, w * 0.055f), shoulder = r * 0.82f;
    const float meshTop = h * 0.29f, cell = std::max(5.0f, w / 13.0f), discY = tip + (meshTop - tip) * 0.62f;
    const float discW = r * 0.7f, discH = std::max(2.0f, w * 0.05f), line = w > 60 ? 2.0f : w > 35 ? 1.4f : 1.0f;
    for (int py = 0; py < th; py++) {
      for (int px = 0; px < tw; px++) {
        const size_t i = static_cast<size_t>(py) * tw + px;
        const float gxp = px - off + 0.5f, y0 = py + 0.5f, side = gxp - r, dx = std::fabs(side);
        // Distance inside the glass: round shoulders on top, small round corners below, and the pinched tip.
        const float top = y0 - tip, corner = top < shoulder ? shoulder : 7, fromEnd = std::min(top, h - y0);
        float in = std::min(r - dx, fromEnd);
        if (fromEnd < corner && dx > r - corner)
          in = corner - sqrtf((dx - r + corner) * (dx - r + corner) + (corner - fromEnd) * (corner - fromEnd));
        if (y0 < tip + 3) {
          const float k = y0 / tip, bead = y0 < tipW ? sqrtf(std::max(0.0f, tipW * tipW - (tipW - y0) * (tipW - y0))) : tipW;
          in = std::max(in, bead * (y0 < tipW ? 1.0f : 0.8f + 1.3f * k * k * k) - dx);
        }
        Rgb c = unpack(bg);
        if (y0 > h - 1 && dx < r * 0.86f) c = y0 > h + 3 ? Rgb{14, 12, 12} : Rgb{44, 36, 34};  // socket
        bool wire = false;
        if (in > -0.5f) {
          // Clear glass, a little lighter to the sides, where it is seen edge-on.
          const float edge = dx / r;
          Rgb glass = mix({20, 16, 15}, {52, 48, 48}, edge * edge * edge * edge);
          if (y0 > meshTop && y0 < h - 5 && dx < r * 0.86f) {
            wire = w > 30 && onMesh(side, y0, cell);  // too fine to see on a small tube
            glass = wire ? Rgb{66, 46, 36} : Rgb{26, 14, 9};
            glass = mix(glass, {104, 62, 36}, ghost[i] * 0.55f);
            if (y0 < meshTop + line) glass = {104, 92, 86};  // the rim of the mesh
          } else if (y0 <= meshTop && y0 > tip) {
            const float ring = sqrtf(side * side / (discW * discW) + (y0 - discY) * (y0 - discY) / (discH * discH));
            if (ring < 1)  // the metal disc
              glass = mix(glass, mix({58, 54, 54}, {128, 122, 120}, ring * ring), std::min(1.0f, (1 - ring) * discH));
            else if (y0 > discY && std::fabs(dx - discW * 0.8f) < line / 2) glass = {90, 84, 82};  // its two posts
          }
          // Reflections: a bright streak on the left, a weaker one on the right.
          const float along = y0 > tip + shoulder * 0.55f && y0 < h - 8 ? 1.0f : 0.0f;
          const float left = std::max(0.0f, 1 - std::fabs(gxp - w * 0.115f) / (line * 1.1f));
          const float right = std::max(0.0f, 1 - std::fabs(gxp - w * 0.9f) / line);
          glass = mix(glass, {188, 180, 176}, along * std::max(left * 0.5f, right * 0.28f));
          if (in < line + 0.5f) glass = mix({124, 114, 110}, glass, std::max(0.0f, std::min(1.0f, in - line + 0.5f)));
          c = mix(c, glass, std::min(1.0f, in + 0.5f));
        }
        if (lit) {
          // Red light from the foot of the tube.
          const float up = (h - y0) / (h * 0.13f);
          if (in > 0 && up > 0 && up < 1) add(c, {215, 22, 16}, (1 - up) * (1 - up) * (1 - 0.4f * dx / r));
          else if (y0 > h - 1 && y0 < h + 3 && dx < r * 0.86f) add(c, {150, 14, 10}, 0.8f);
          const float glow = near[i] * 0.7f + wide[i] * 1.6f;
          add(c, red ? kGlowRed : kGlow, std::min(0.95f, in > 0 ? glow : glow * 0.4f));  // the glass holds most of it back
          // The digit: orange at its edge, yellow in the middle; the mesh in front takes a little of it.
          const Rgb hot = mix(red ? Rgb{255, 36, 60} : Rgb{255, 88, 16}, red ? Rgb{255, 150, 150} : Rgb{255, 168, 72}, near[i]);
          c = mix(c, hot, core[i] * (wire && w > 60 ? 0.84f : 1.0f));
        }
        t.px[i] = pack(c, grain);
      }
    }
  }
  show(gfx, t, x - kTubeGap / 2, y);
}

// The small neon bulb that stands for the point: a glass capsule kit.point x h with a glowing electrode.
void neonPoint(lgfx::LovyanGFX& gfx, const TubeKit& kit, int x, int y, int h, bool lit) {
  const int cx = x + (kit.point - kit.gap) / 2, w = 12, left = cx - w / 2;
  gfx.fillSmoothRoundRect(cx - 2, y, 4, 8, 2, 0x7B8D);
  gfx.fillSmoothRoundRect(left, y + 4, w, h - 4, 5, lit ? 0x8A85 : 0x5A89);
  gfx.fillSmoothRoundRect(left + 1, y + 5, w - 2, h - 6, 4, lit ? 0x4882 : 0x1861);
  if (lit) {
    gfx.fillSmoothRoundRect(left + 1, y + h / 2 - 5, w - 2, 16, 4, 0xB9C2);
    gfx.fillSmoothRoundRect(left + 2, y + h / 2 - 3, w - 4, 12, 3, 0xFB43);
    gfx.fillRect(left + 4, y + h / 2, w - 8, 6, 0xFE4C);
    gfx.fillRect(left + 2, y + h - 4, w - 4, 3, 0xC0C2);
  } else {
    gfx.fillRect(left + 4, y + h / 2 - 2, w - 8, 10, 0x4A28);
  }
  gfx.fillRect(left + 1, y + h, w - 2, kit.base, 0x1082);
}

// The black board under a row of tubes, w wide from x; y: the top of its tubes' sockets.
void tubeBoard(lgfx::LovyanGFX& gfx, const TubeKit& kit, int x, int y, int w) {
  gfx.fillSmoothRoundRect(x - 8, y + kit.base - 6, w + 16, 12, 3, 0x0020);
  gfx.fillRect(x - 5, y + kit.base - 6, w + 10, 1, 0x528A);
  gfx.fillRect(x - 5, y + kit.base + 3, w + 10, 1, 0x3A45);  // the edge of the circuit board
  gfx.fillSmoothRoundRect(x - 6, y + kit.base - 9, 7, 4, 1, 0x31A6);  // two screws
  gfx.fillSmoothRoundRect(x + w - 1, y + kit.base - 9, 7, 4, 1, 0x31A6);
}

// A neon bar: a glass pipe w x h with `part` of it glowing. state: 0 out, 1 orange, 2 red.
void neonBar(lgfx::LovyanGFX& gfx, int x, int y, int w, int h, float part, int state, uint16_t bg) {
  const int inset = std::max(3, h / 5), r = h / 2;
  const bool lit = state != 0 && part > 0;
  const uint16_t body = state == 2 ? 0xF9AA : 0xFB44, core = state == 2 ? 0xFCB2 : 0xFD8B;
  const int len = std::max(h - 2 * inset, static_cast<int>(part * (w - 2 * inset)));
  constexpr uint16_t kInside = 0x1061;
  if (lit)  // the glow around the pipe
    for (int e = 6; e > 0; e--)
      gfx.fillSmoothRoundRect(x - e, y - e, len + 2 * inset + 2 * e, h + 2 * e, r + e, blend565(bg, body, (7 - e) * (7 - e) * 3));
  gfx.fillSmoothRoundRect(x, y, w, h, r, 0x51E6);
  gfx.fillSmoothRoundRect(x + 2, y + 2, w - 4, h - 4, r - 2, kInside);
  if (!lit) return;
  for (int e = inset - 2; e > 0; e--)  // and inside it
    gfx.fillSmoothRoundRect(x + inset - e, y + inset - e, len + 2 * e, h - 2 * inset + 2 * e, r - inset + e,
                              blend565(kInside, body, 130 / (e + 1)));
  const int bh = h - 2 * inset;
  gfx.fillSmoothRoundRect(x + inset, y + inset, len, bh, bh / 2, body);
  if (bh >= 6 && len > bh) gfx.fillSmoothRoundRect(x + inset + 2, y + inset + bh / 3, len - 4, bh / 3, bh / 6, core);
}

}  // namespace bms::ui::retro
