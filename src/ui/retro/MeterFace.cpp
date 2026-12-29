#include "ui/retro/MeterFace.h"
#include <M5Unified.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>
#include "core/Color565.h"
#include "ui/retro/Psram.h"

namespace bms::ui::retro {

namespace {

// Smooth noise 0..255 that repeats every 128 px, for uneven ink and grime.
const uint8_t* noiseTile() {
  static PsramVector<uint8_t> kept;
  if (!kept.empty()) return kept.data();
  kept.resize(128 * 128);
  uint8_t* tile = kept.data();
  const auto at = [](int x, int y, int cells, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(x % cells) * 374761393u + static_cast<uint32_t>(y % cells) * 668265263u + seed;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 255);
  };
  for (int y = 0; y < 128; y++) {
    for (int x = 0; x < 128; x++) {
      float sum = 0;
      for (int cells : {8, 32}) {
        const float fx = x * cells / 128.0f, fy = y * cells / 128.0f;
        const int ix = fx, iy = fy;
        const float u = fx - ix, v = fy - iy, su = u * u * (3 - 2 * u), sv = v * v * (3 - 2 * v);
        const float top = at(ix, iy, cells, cells) * (1 - su) + at(ix + 1, iy, cells, cells) * su;
        const float low = at(ix, iy + 1, cells, cells) * (1 - su) + at(ix + 1, iy + 1, cells, cells) * su;
        sum += (top * (1 - sv) + low * sv) * (cells == 8 ? 0.65f : 0.35f);
      }
      tile[y * 128 + x] = static_cast<uint8_t>(sum);
    }
  }
  return tile;
}

constexpr int kPaper[3] = {0xE8, 0xE0, 0xC8};  // kCream as 16-bit colour holds it

// An empty face w x h at (x, y) with its stains, lit by the bulb behind it (dull: out). Worked out once for each
// place and kept, as it takes about 0.1 s; nullptr without memory.
const uint16_t* litPaper(int x, int y, int w, int h, bool dull) {
  struct Kept {
    int x, y, w, h;
    bool dull;
    uint16_t* px;
  };
  static std::vector<Kept> kept;
  for (const Kept& k : kept)
    if (k.x == x && k.y == y && k.w == w && k.h == h && k.dull == dull) return k.px;
  auto* px = static_cast<uint16_t*>(heap_caps_malloc(static_cast<size_t>(w) * h * 2, MALLOC_CAP_SPIRAM));
  if (!px) return nullptr;
  kept.push_back({x, y, w, h, dull, px});

  const uint8_t* noise = noiseTile();
  // The light by squared distance from the bulb: colour stops at 0, 1/4, 1/2 and 1 of the table.
  static constexpr int kLit[4][3] = {{255, 224, 138}, {250, 196, 92}, {232, 162, 62}, {184, 112, 38}};
  static constexpr int kUnlit[4][3] = {{196, 184, 154}, {190, 178, 148}, {180, 168, 139}, {160, 148, 121}};
  const auto& stops = dull ? kUnlit : kLit;
  const int bx = w / 2, by = h * 58 / 100, ax2 = (w * 58 / 100) * (w * 58 / 100), ay2 = (h * 78 / 100) * (h * 78 / 100);
  const int fine = h < 130 ? 0 : 1, rim = std::min(12, h / 10);
  uint32_t grain = 0x9E3779B9u ^ (x * 31 + y);
  for (int r = 0; r < h; r++) {
    for (int c = 0; c < w; c++) {
      const int i = std::min(255, (c - bx) * (c - bx) * 256 / ax2 + (r - by) * (r - by) * 256 / ay2);
      const int k = i < 64 ? 0 : i < 128 ? 1 : 2, from = k * 64, span = k == 2 ? 128 : 64;
      const int patch = noise[(((y + r) >> fine) & 127) * 128 + (((x + c) >> fine) & 127)];  // blotches of about 30 px
      const int stain = std::max(0, 112 - patch) >> 2;  // brown: takes little red, more blue
      const int edge = std::min(std::min(c, w - 1 - c), std::min(r, h - 1 - r));
      const int shade = 256 - (edge < rim ? (rim - edge) * 84 / rim : 0);  // the shadow of the frame
      grain = grain * 1664525u + 1013904223u;
      const int dither = static_cast<int>(grain >> 29) - 4;  // hides the steps of 16-bit colour
      const auto channel = [&](int n, int part) {
        const int l = stops[k][n] + (stops[k + 1][n] - stops[k][n]) * (i - from) / span;
        return std::max(0, std::min(255, (l * part >> 8) + dither));
      };
      px[r * w + c] = __builtin_bswap16(rgb(channel(0, shade - stain / 4), channel(1, shade - stain), channel(2, shade - 2 * stain)));
    }
  }
  return px;
}

}  // namespace

// Ages a finished face and lights it: the ink is worn and smeared in patches, and an old bulb glows behind the
// middle, or is out on a dull face. Draw what stands in front of the face (lamp, needle) after it.
__attribute__((optimize("O3"))) void lightFace(M5Canvas& canvas, int x, int y, int w, int h, bool dull) {
  const uint16_t* lit = litPaper(x, y, w, h, dull);
  if (!lit) return;
  const uint8_t* noise = noiseTile();
  auto* px = static_cast<uint16_t*>(canvas.getBuffer());
  const uint16_t paper = __builtin_bswap16(dull ? kDull : kCream), frame = __builtin_bswap16(kFrame);
  const int fine = h < 130 ? 0 : 1, drag = h < 130 ? 205 : 232;  // smaller blotches and smears on a small face
  std::vector<uint16_t> row(w), out(w);  // each row is worked on in fast memory
  for (int r = 0; r < h; r++, lit += w) {
    uint16_t* line = px + static_cast<size_t>(y + r) * canvas.width() + x;
    std::memcpy(row.data(), line, w * 2);
    std::memcpy(out.data(), lit, w * 2);
    const uint8_t* patches = noise + (((y + r) >> fine) & 127) * 128;
    const uint8_t* fines = noise + ((y + r) * 3 & 127) * 128;
    int smear = 0;
    for (int c = 0; c < w; c++) {
      if (row[c] == paper && smear < 8) continue;
      if (row[c] == frame) {  // the frame's rounded corners
        out[c] = frame;
        continue;
      }
      const int patch = patches[((x + c) >> fine) & 127];
      const uint16_t p = __builtin_bswap16(row[c]), l = __builtin_bswap16(out[c]);
      // How far the print covers the paper, less where it is worn.
      const int keep = 244 - std::max(0, patch - 125) * 5 / 8 - std::max(0, fines[(x + c) * 3 & 127] - 135) / 2;
      const bool ink = row[c] != paper;
      const int inkR = ink ? std::max(0, kPaper[0] - ((p >> 8) & 0xF8)) * keep >> 8 : 0;
      const int inkG = ink ? std::max(0, kPaper[1] - ((p >> 3) & 0xFC)) * keep >> 8 : 0;
      const int inkB = ink ? std::max(0, kPaper[2] - ((p << 3) & 0xF8)) * keep >> 8 : 0;
      // Smudge: the ink dragged to the right, only in some patches.
      smear = std::max(inkG, smear * drag >> 8);
      const int left = 256 - (smear * std::max(0, 135 - patch) >> 8);
      const int red = ((l >> 8) & 0xF8) * (kPaper[0] - inkR) / kPaper[0] * left >> 8;
      const int green = ((l >> 3) & 0xFC) * (kPaper[1] - inkG) / kPaper[1] * left >> 8;
      const int blue = ((l << 3) & 0xF8) * (kPaper[2] - inkB) / kPaper[2] * left >> 8;
      out[c] = __builtin_bswap16(static_cast<uint16_t>(((red & 0xF8) << 8) | ((green & 0xFC) << 3) | (blue >> 3)));
    }
    std::memcpy(line, out.data(), w * 2);
  }
}

// Part of a ring between the radii r0 and r1, from angle a0 to a1 clockwise from upright, with blended edges.
void faceArc(lgfx::LovyanGFX& gfx, int cx, int cy, float r0, float r1, float a0, float a1, uint16_t col, uint16_t face) {
  const int out = static_cast<int>(r1) + 1;
  const int last = -static_cast<int>(r0 * cosf(std::max(-a0, a1))) + 2;  // nothing of it is lower
  for (int dy = -out; dy <= last; dy++) {
    for (int dx = -out; dx <= out; dx++) {
      const int d2 = dx * dx + dy * dy;
      if (d2 > out * out || d2 < (r0 - 1) * (r0 - 1)) continue;
      const float d = sqrtf(d2), a = atan2f(dx, -dy);
      const float cover = std::min(std::min(r1 - d, d - r0), std::min(a - a0, a1 - a) * d) + 0.5f;
      if (cover <= 0) continue;
      gfx.drawPixel(cx + dx, cy + dy, cover < 1 ? blend565(face, col, static_cast<int>(cover * 255)) : col);
    }
  }
}

// A row of small glass bulbs centred on row `mid`, lit from the left up to `part` of them; the last one glows partly.
// state: 0 out (no link), 1 amber, 2 red. At least one glows red, so a cell far below its limit shows too.
void glassBulbs(lgfx::LovyanGFX& gfx, int x, int mid, int w, float part, int state, uint16_t bg, int kPitch) {
  const int kTileH = kPitch * 36 / 28, kGlass = kPitch * 10 / 28, kReach = kPitch * 20 / 28;  // radius of the glass and of its glow
  const float s = kPitch / 28.0f;
  const int n = std::max(1, w / kPitch);
  float lit = state == 0 ? 0 : part * n;
  if (state == 2) lit = std::max(1.0f, lit);
  const auto level = [&](int i) {  // 0 out .. 8 fully lit
    return i < 0 || i >= n ? 0 : static_cast<int>(lroundf(8 * std::max(0.0f, std::min(1.0f, lit - i))));
  };
  // A bulb with the light of its neighbours, drawn once and kept: there are few different ones.
  static std::map<int, PsramVector<uint16_t>> kept;
  for (int i = 0; i < n; i++) {
    const int key = kPitch * 2048 + ((state == 2) * 9 + level(i - 1)) * 81 + level(i) * 9 + level(i + 1);
    if (kept.size() > 60 && !kept.count(key)) kept.clear();
    PsramVector<uint16_t>& tile = kept[key];
    if (tile.empty()) {
      const uint16_t core = state == 2 ? rgb(0xFF, 0xB0, 0x90) : rgb(0xFF, 0xF2, 0xB8);
      const uint16_t body = state == 2 ? rgb(0xF0, 0x40, 0x28) : rgb(0xFF, 0xB0, 0x38);
      const uint16_t dark = rgb(0x4A, 0x3A, 0x2A), rim = rgb(0x12, 0x0E, 0x0A);
      const int on = level(i) * 255 / 8;
      tile.resize(kPitch * kTileH);
      for (int py = 0; py < kTileH; py++) {
        for (int px = 0; px < kPitch; px++) {
          const float dx = px - kPitch / 2, dy = py - kTileH / 2, d = sqrtf(dx * dx + dy * dy);
          float glow = 0;
          for (int side = -1; side <= 1; side++) {
            const float far = side == 0 ? d : sqrtf((dx - side * kPitch) * (dx - side * kPitch) + dy * dy);
            const float f = std::max(0.0f, std::min(1.0f, (kReach - far) / (kReach - kGlass)));
            glow += f * f * level(i + side) / 8.0f;
          }
          uint16_t c = blend565(bg, body, static_cast<int>(std::min(1.0f, glow) * 80));
          if (d < kGlass + 1) {
            // Glass: a hot middle fading to the bulb's colour, or dark brown when out; then its metal rim.
            const float t = std::min(1.0f, d / kGlass);
            uint16_t g = blend565(blend565(dark, rim, static_cast<int>(t * t * 150)),
                                  blend565(core, body, static_cast<int>(std::min(1.0f, t * 1.35f) * 255)), on);
            g = blend565(g, rim, static_cast<int>(std::max(0.0f, std::min(1.0f, d - kGlass + 1.5f)) * (220 - on / 2)));
            const float shine = sqrtf((dx + s * 3) * (dx + s * 3) + (dy + s * 4) * (dy + s * 4));
            if (shine < 2.5f) g = blend565(g, 0xFFFF, static_cast<int>((2.5f - shine) / 2.5f * (on > 128 ? 200 : 110)));
            c = d > kGlass ? blend565(c, g, static_cast<int>((kGlass + 1 - d) * 255)) : g;
          }
          tile[py * kPitch + px] = c;
        }
      }
    }
    gfx.pushImage(x + i * kPitch, mid - kTileH / 2, kPitch, kTileH, reinterpret_cast<const lgfx::rgb565_t*>(tile.data()));
  }
}

}  // namespace bms::ui::retro
