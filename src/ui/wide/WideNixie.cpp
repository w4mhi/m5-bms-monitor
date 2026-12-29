// Nixie on the Tab5, after real IN-14 style tubes: glass with a pinched tip and a metal disc, a honeycomb mesh, all
// the unlit digits tangled behind the glowing one, red light at the foot, neon bulbs for points, on a black board.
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
constexpr int kBaseH = 12;   // a tube's socket below the glass
constexpr int kPointW = 18;  // a neon bulb between two tubes
constexpr int kTubeGap = 6;  // between two tubes; half of it on each side belongs to the tube's picture
constexpr int kHalo = 14;    // the glow around a text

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
using Mask = std::vector<float>;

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
Mask textMask(const Font& f, const std::string& s, int w, int h, int x, int top) {
  M5Canvas c;
  c.setColorDepth(16);
  c.setPsram(true);
  if (!c.createSprite(w, h)) return {};
  c.fillScreen(TFT_BLACK);
  c.setFont(f.font);
  c.setTextColor(TFT_WHITE);
  c.setTextDatum(top_left);
  c.drawString(s.c_str(), x, top);
  Mask m(static_cast<size_t>(w) * h);
  for (int y = 0; y < h; y++)
    for (int i = 0; i < w; i++) m[y * w + i] = ((c.readPixel(i, y) >> 5) & 63) / 63.0f;
  return m;
}

// One character with its ink centred on (cx, cy). A minus is the bar of the plus, as wide as it.
Mask glyphMask(const Font& f, char ch, int w, int h, int cx, int cy) {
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
  std::vector<uint16_t> px;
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
const Mask& cathodes(const Font& f, char ch, bool digit, int w, int h, int cx, int cy) {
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

const Font& digitFont(int glassH) { return glassH > 170 ? huge() : glassH > 100 ? nixieDigits() : big(); }

}  // namespace

// Glowing text on the plain colour `bg`; align as in text(). Returns the text's width.
int WideUi::glowText(const Font& f, const std::string& s, int x, int capTop, uint16_t bg, bool red, int align) {
  const int tw = textW(f, s);
  Tile& t = tileFor("g" + std::to_string(f.cap) + "," + std::to_string(bg) + (red ? "r" : "o") + s);
  if (t.px.empty()) {
    const int w = tw + 2 * kHalo, h = f.cap + 2 * kHalo + 4;
    const Mask m = textMask(f, s, w, h, kHalo, kHalo - (f.base - f.cap));
    if (m.empty()) return text(f, s, x, capTop, skin_->accent, align);
    Mask near = m, wide = m;
    blur(near, w, h, 2);
    blur(wide, w, h, 5);
    t.w = w, t.h = h;
    t.px.resize(m.size());
    uint32_t grain = 77;
    for (size_t i = 0; i < m.size(); i++) {
      Rgb c = unpack(bg);
      add(c, red ? kGlowRed : kGlow, std::min(0.95f, near[i] * 0.7f + wide[i] * 1.05f));
      t.px[i] = pack(mix(c, red ? kCoreRed : kCore, m[i]), grain);
    }
  }
  show(*gfx_, t, x - (align == 1 ? tw / 2 : align == 2 ? tw : 0) - kHalo, capTop - kHalo);
  return tw;
}

// A tube, its glass w x h with the tip at the top, the top left at (x, y), its socket kBaseH below. `ch` glows when
// lit; without light the tube still shows its digits.
void WideUi::tube(int x, int y, int w, int h, char ch, bool lit, bool red) {
  const uint16_t bg = skin_->card;
  Tile& t = tileFor("t" + std::to_string(w) + "x" + std::to_string(h) + ch + (lit ? red ? "r" : "o" : "-"));
  if (t.px.empty()) {
    const int tw = w + kTubeGap, th = h + kBaseH, off = kTubeGap / 2;
    const bool digit = ch >= '0' && ch <= '9';
    const Font& f = digit ? digitFont(h) : h > 100 ? big() : medium();
    const int gx = off + w / 2, gy = h * 60 / 100;
    const Mask& ghost = cathodes(f, ch, digit, tw, th, gx, gy);
    const Mask core = lit ? glyphMask(f, ch, tw, th, gx, gy) : Mask(static_cast<size_t>(tw) * th);
    if (ghost.empty() || core.empty()) return;
    Mask near = core, wide = core;
    if (lit) {
      blur(near, tw, th, std::max(1, h / 60));
      blur(wide, tw, th, std::max(4, h / 11));
    }
    t.w = tw, t.h = th;
    t.px.resize(core.size());
    uint32_t grain = 1234;
    const float r = w / 2.0f, tip = std::max(6.0f, h * 0.08f), tipW = std::max(2.5f, w * 0.055f), shoulder = r * 0.82f;
    const float meshTop = h * 0.29f, cell = std::max(5.0f, w / 13.0f), discY = tip + (meshTop - tip) * 0.62f;
    const float discW = r * 0.7f, discH = std::max(2.0f, w * 0.05f), line = w > 60 ? 2.0f : 1.4f;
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
            wire = onMesh(side, y0, cell);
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
  show(*gfx_, t, x - kTubeGap / 2, y);
}

// The small neon bulb that stands for the point: a glass capsule kPointW x h with a glowing electrode.
void WideUi::neonPoint(int x, int y, int h, bool lit) {
  const int cx = x + (kPointW - kTubeGap) / 2, w = 12, left = cx - w / 2;
  gfx_->fillSmoothRoundRect(cx - 2, y, 4, 8, 2, 0x7B8D);
  gfx_->fillSmoothRoundRect(left, y + 4, w, h - 4, 5, lit ? 0x8A85 : 0x5A89);
  gfx_->fillSmoothRoundRect(left + 1, y + 5, w - 2, h - 6, 4, lit ? 0x4882 : 0x1861);
  if (lit) {
    gfx_->fillSmoothRoundRect(left + 1, y + h / 2 - 5, w - 2, 16, 4, 0xB9C2);
    gfx_->fillSmoothRoundRect(left + 2, y + h / 2 - 3, w - 4, 12, 3, 0xFB43);
    gfx_->fillRect(left + 4, y + h / 2, w - 8, 6, 0xFE4C);
    gfx_->fillRect(left + 2, y + h - 4, w - 4, 3, 0xC0C2);
  } else {
    gfx_->fillRect(left + 4, y + h / 2 - 2, w - 8, 10, 0x4A28);
  }
  gfx_->fillRect(left + 1, y + h, w - 2, kBaseH, 0x1082);
}

// The black board under a row of tubes, w wide from x; y: the top of its tubes' sockets.
void WideUi::tubeBoard(int x, int y, int w) {
  gfx_->fillSmoothRoundRect(x - 8, y + kBaseH - 6, w + 16, 12, 3, 0x0020);
  gfx_->fillRect(x - 5, y + kBaseH - 6, w + 10, 1, 0x528A);
  gfx_->fillRect(x - 5, y + kBaseH + 3, w + 10, 1, 0x3A45);  // the edge of the circuit board
  gfx_->fillSmoothRoundRect(x - 6, y + kBaseH - 9, 7, 4, 1, 0x31A6);  // two screws
  gfx_->fillSmoothRoundRect(x + w - 1, y + kBaseH - 9, 7, 4, 1, 0x31A6);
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

// A neon bar: a glass pipe w x h with `part` of it glowing. state: 0 out, 1 orange, 2 red.
void WideUi::neonBar(int x, int y, int w, int h, float part, int state) {
  const int inset = std::max(3, h / 5), r = h / 2;
  const bool lit = state != 0 && part > 0;
  const uint16_t body = state == 2 ? 0xF9AA : 0xFB44, core = state == 2 ? 0xFCB2 : 0xFD8B;
  const int len = std::max(h - 2 * inset, static_cast<int>(part * (w - 2 * inset)));
  constexpr uint16_t kInside = 0x1061;
  if (lit)  // the glow around the pipe
    for (int e = 6; e > 0; e--)
      gfx_->fillSmoothRoundRect(x - e, y - e, len + 2 * inset + 2 * e, h + 2 * e, r + e, blend565(skin_->card, body, (7 - e) * (7 - e) * 3));
  gfx_->fillSmoothRoundRect(x, y, w, h, r, 0x51E6);
  gfx_->fillSmoothRoundRect(x + 2, y + 2, w - 4, h - 4, r - 2, kInside);
  if (!lit) return;
  for (int e = inset - 2; e > 0; e--)  // and inside it
    gfx_->fillSmoothRoundRect(x + inset - e, y + inset - e, len + 2 * e, h - 2 * inset + 2 * e, r - inset + e,
                              blend565(kInside, body, 130 / (e + 1)));
  const int bh = h - 2 * inset;
  gfx_->fillSmoothRoundRect(x + inset, y + inset, len, bh, bh / 2, body);
  if (bh >= 6 && len > bh) gfx_->fillSmoothRoundRect(x + inset + 2, y + inset + bh / 3, len - 4, bh / 3, bh / 6, core);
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
