// Meter on the Tab5: old panel instruments. Cream needle dials, indicator lamps and drum-counter digits.
#include <M5Unified.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include "core/Color565.h"
#include "core/TextFormat.h"
#include "ui/Chrome.h"
#include "ui/Ui.h"
#include "ui/wide/Style.h"
#include "ui/wide/WideUi.h"

namespace bms::ui::wide {

namespace {

constexpr uint16_t rgb(int r, int g, int b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
constexpr uint16_t kFrame = rgb(0x0B, 0x0A, 0x09);
constexpr uint16_t kCream = rgb(0xED, 0xE2, 0xC8);
constexpr uint16_t kDull = rgb(0xD3, 0xCA, 0xB0);    // the face of a battery without a link
constexpr uint16_t kInk = rgb(0x26, 0x1A, 0x10);
constexpr uint16_t kInkSoft = rgb(0x58, 0x46, 0x30);
constexpr uint16_t kHub = rgb(0x1C, 0x18, 0x14);
constexpr uint16_t kNeedle = rgb(0xA8, 0x1C, 0x14);  // also the low zone and alerts on a face
constexpr uint16_t kArc = rgb(0xC4, 0xBB, 0xA5);
constexpr uint16_t kLampOff = rgb(0x4A, 0x45, 0x40);

constexpr int kMargin = 16;
constexpr int kLampW = 40;    // an indicator lamp with the gap to its label
constexpr int kRim = 7;       // the black frame around a face
constexpr int kPivotUp = 17;  // the needle's pivot above the lower edge of the instrument
constexpr float kDeg = 3.14159265f / 180.0f;
constexpr float kHalf = 57.0f * kDeg;  // the scale runs this far to each side of upright

float scaleAngle(float part) { return (std::max(0.0f, std::min(1.0f, part)) * 2 - 1) * kHalf; }

// Radius of the ticks' outer end on an instrument h px high.
int dialRadius(int h) { return h - kPivotUp - kRim - 32; }

// Smooth noise 0..255 that repeats every 128 px, for uneven ink and grime.
const uint8_t* noiseTile() {
  static uint8_t tile[128 * 128];
  static bool made = false;
  if (made) return tile;
  made = true;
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
  uint32_t grain = 0x9E3779B9u ^ (x * 31 + y);
  for (int r = 0; r < h; r++) {
    for (int c = 0; c < w; c++) {
      const int i = std::min(255, (c - bx) * (c - bx) * 256 / ax2 + (r - by) * (r - by) * 256 / ay2);
      const int k = i < 64 ? 0 : i < 128 ? 1 : 2, from = k * 64, span = k == 2 ? 128 : 64;
      const int patch = noise[(((y + r) >> 1) & 127) * 128 + (((x + c) >> 1) & 127)];  // blotches of about 30 px
      const int stain = std::max(0, 112 - patch) >> 2;  // brown: takes little red, more blue
      const int edge = std::min(std::min(c, w - 1 - c), std::min(r, h - 1 - r));
      const int shade = 256 - (edge < 12 ? (12 - edge) * 7 : 0);  // the shadow of the frame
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

std::string temperature(const BatteryView& b, TempUnit u) {
  const bool hot = !linkDown(b) && b.alerts.isActive(AlertKind::TempHigh);
  return view::readout(b.reading, b.hasReading, u, hot).temp + " \xC2\xB0" + view::unitLetter(u);
}

}  // namespace

// Letter-spaced text; align as in text().
int WideUi::spaced(const Font& f, const std::string& s, int x, int capTop, uint16_t col, int extra, int align) {
  gfx_->setFont(f.font);
  gfx_->setTextSize(1);
  gfx_->setTextColor(col);
  const int w = chrome::spacedWidth(*gfx_, s.c_str(), extra);
  chrome::spaced(*gfx_, s.c_str(), x - (align == 1 ? w / 2 : align == 2 ? w : 0), capTop - (f.base - f.cap), extra);
  return w;
}

// Ages a finished face and lights it: the ink is worn and smeared in patches, and an old bulb glows behind the
// middle, or is out on a dull face. Draw what stands in front of the face (lamp, needle) after it.
__attribute__((optimize("O3"))) void WideUi::meterLight(int x, int y, int w, int h, bool dull) {
  if (!canvas_) return;
  x += kRim, y += kRim, w -= 2 * kRim, h -= 2 * kRim;
  const uint16_t* lit = litPaper(x, y, w, h, dull);
  if (!lit) return;
  const uint8_t* noise = noiseTile();
  auto* px = static_cast<uint16_t*>(canvas_->getBuffer());
  const uint16_t paper = __builtin_bswap16(dull ? kDull : kCream), frame = __builtin_bswap16(kFrame);
  std::vector<uint16_t> row(w), out(w);  // each row is worked on in fast memory
  for (int r = 0; r < h; r++, lit += w) {
    uint16_t* line = px + static_cast<size_t>(y + r) * kW + x;
    std::memcpy(row.data(), line, w * 2);
    std::memcpy(out.data(), lit, w * 2);
    const uint8_t* patches = noise + (((y + r) >> 1) & 127) * 128;
    const uint8_t* fines = noise + ((y + r) * 3 & 127) * 128;
    int smear = 0;
    for (int c = 0; c < w; c++) {
      if (row[c] == paper && smear < 8) continue;
      if (row[c] == frame) {  // the frame's rounded corners
        out[c] = frame;
        continue;
      }
      const int patch = patches[((x + c) >> 1) & 127];
      const uint16_t p = __builtin_bswap16(row[c]), l = __builtin_bswap16(out[c]);
      // How far the print covers the paper, less where it is worn.
      const int keep = 244 - std::max(0, patch - 125) * 5 / 8 - std::max(0, fines[(x + c) * 3 & 127] - 135) / 2;
      const bool ink = row[c] != paper;
      const int inkR = ink ? std::max(0, kPaper[0] - ((p >> 8) & 0xF8)) * keep >> 8 : 0;
      const int inkG = ink ? std::max(0, kPaper[1] - ((p >> 3) & 0xFC)) * keep >> 8 : 0;
      const int inkB = ink ? std::max(0, kPaper[2] - ((p << 3) & 0xF8)) * keep >> 8 : 0;
      // Smudge: the ink dragged to the right, only in some patches.
      smear = std::max(inkG, smear * 232 >> 8);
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
void WideUi::meterArc(int cx, int cy, float r0, float r1, float a0, float a1, uint16_t col, uint16_t face) {
  const int out = static_cast<int>(r1) + 1;
  const int last = -static_cast<int>(r0 * cosf(std::max(-a0, a1))) + 2;  // nothing of it is lower
  for (int dy = -out; dy <= last; dy++) {
    for (int dx = -out; dx <= out; dx++) {
      const int d2 = dx * dx + dy * dy;
      if (d2 > out * out || d2 < (r0 - 1) * (r0 - 1)) continue;
      const float d = sqrtf(d2), a = atan2f(dx, -dy);
      const float cover = std::min(std::min(r1 - d, d - r0), std::min(a - a0, a1 - a) * d) + 0.5f;
      if (cover <= 0) continue;
      gfx_->drawPixel(cx + dx, cy + dy, cover < 1 ? blend565(face, col, static_cast<int>(cover * 255)) : col);
    }
  }
}

uint16_t WideUi::meterFace(int x, int y, int w, int h, bool dull) {
  const uint16_t face = dull ? kDull : kCream;
  gfx_->fillSmoothRoundRect(x, y, w, h, 14, kFrame);
  gfx_->fillSmoothRoundRect(x + kRim, y + kRim, w - 2 * kRim, h - 2 * kRim, 8, face);
  return face;
}

void WideUi::meterTick(int cx, int cy, float a, int r0, int r1, float halfWidth) {
  gfx_->drawWideLine(cx + sinf(a) * r0, cy - cosf(a) * r0, cx + sinf(a) * r1, cy - cosf(a) * r1, halfWidth, kInk);
}

// The needle and the black hub over its pivot, cut off by the lower rim.
void WideUi::meterNeedle(int cx, int cy, int len, int hub, float a) {
  gfx_->drawWedgeLine(cx, cy, cx + sinf(a) * len, cy - cosf(a) * len, 3.0f, 1.2f, kNeedle);
  gfx_->setClipRect(cx - hub - 2, cy - hub - 2, 2 * hub + 4, hub + 2 + kPivotUp - kRim);
  gfx_->fillSmoothCircle(cx, cy, hub, kHub);
  gfx_->fillSmoothCircle(cx, cy - hub / 4, std::max(3, hub / 9), kInkSoft);
  gfx_->clearClipRect();
}

// The charge dial: 0-100 % with the low zone up to the "charge below" limit in red. `labels`: every how many %.
void WideUi::chargeDial(const BatteryView& b, const Model& m, int x, int y, int w, int h, int minor, int labels) {
  const bool down = linkDown(b);
  const uint16_t face = meterFace(x, y, w, h, down);
  const int cx = x + w / 2, cy = y + h - kPivotUp, r = dialRadius(h);
  const bool large = h > 260;
  meterArc(cx, cy, r + 9, r + 15, -kHalf - 0.03f, kHalf + 0.03f, kArc, face);
  const int low = m.settings ? m.settings->alerts.soc_low_pct : AlertLimits{}.soc_low_pct;
  const int major = large ? 26 : 20;
  if (low > 0) meterArc(cx, cy, r - major + 5, r - major + 15, -kHalf, scaleAngle(low / 100.0f), kNeedle, face);
  for (int p = 0; p <= 100; p += minor) {
    const bool big = p % 10 == 0;
    meterTick(cx, cy, scaleAngle(p / 100.0f), r - (big ? major : major * 6 / 10), r, big ? 1.5f : 1.0f);
  }
  const Font& f = h > 340 ? title() : small();
  for (int p = 0; p <= 100; p += labels) {
    const float a = scaleAngle(p / 100.0f);
    const int at = r - major - f.cap / 2 - 14;
    text(f, std::to_string(p), cx + lroundf(sinf(a) * at), cy - lroundf(cosf(a) * at) - f.cap / 2, kInk, 1);
  }

  const view::Look l = lookOf(b);
  const int ty = cy - r * (large ? 46 : 50) / 100;
  if (down || l == view::Look::Alert) spaced(small(), view::lookLabel(l, b.alerts), cx, ty, kNeedle, 3, 1);
  else spaced(small(), large ? "% CHARGE" : "%", cx, ty, large ? kInk : kInkSoft, 3, 1);
  if (large) {
    const std::string sub = down ? (b.hasReading ? chrome::upper(ageText(b.ageS)) : "NO READING")
                                 : fmt("%.1f / %.1f Ah", b.reading.remaining_ah, b.reading.full_ah);
    text(small(), sub, cx, ty + 36, kInkSoft, 1);
  }
}

// Lights the face once its print is complete, then adds the needle and the indicator lamp in front of it. Without a
// link the bulb is out and the needle rests at 0, as on an instrument with no signal.
void WideUi::finishDial(const BatteryView& b, int x, int y, int w, int h, int lampX, int lampMid) {
  const bool down = linkDown(b);
  meterLight(x, y, w, h, down);
  meterNeedle(x + w / 2, y + h - kPivotUp, dialRadius(h) - 2, h > 260 ? h / 8 : 28,
              scaleAngle(down ? 0 : b.reading.soc_pct / 100.0f));
  meterLamp(b, lampX, lampMid);
}

// The indicator lamp in the battery's colour; its label is printed at x + kLampW.
void WideUi::meterLamp(const BatteryView& b, int x, int mid) {
  constexpr int kR = 13;
  const uint16_t col = linkDown(b) ? kLampOff : skin_->battery(b);
  gfx_->fillSmoothCircle(x + kR, mid, kR + 3, kFrame);
  gfx_->fillSmoothCircle(x + kR, mid, kR, col);
  gfx_->fillSmoothCircle(x + kR - 4, mid - 4, 4, blend565(col, 0xFFFF, 130));
}

// A number on counter drums, digits bw x bh each, from x or (align 2) ending there; returns the width.
int WideUi::drums(const Font& f, const std::string& s, int x, int y, int bw, int bh, bool dim, int align) {
  constexpr int kGap = 3, kDotW = 14;
  int w = -kGap;
  for (char c : s) w += (c == '.' ? kDotW : bw) + kGap;
  if (align == 2) x -= w;
  for (char c : s) {
    const std::string one(1, c);
    if (c == '.') {
      text(f, one, x + kDotW / 2, y + (bh - f.cap) / 2, skin_->text, 1);
      x += kDotW + kGap;
      continue;
    }
    gfx_->fillRect(x, y, bw, bh, kFrame);
    gfx_->drawFastHLine(x, y, bw, skin_->track);
    gfx_->drawFastHLine(x, y + bh - 1, bw, skin_->track);
    text(f, one, x + bw / 2, y + (bh - f.cap) / 2, dim ? skin_->grey : skin_->text, 1);
    x += bw + kGap;
  }
  return w;
}

// A row of small glass bulbs centred on row `mid`, lit from the left up to `part` of them; the last one glows partly.
// state: 0 out (no link), 1 amber, 2 red. At least one glows red, so a cell far below its limit shows too.
void WideUi::meterBulbs(int x, int mid, int w, float part, int state) {
  constexpr int kPitch = 28, kTileH = 36, kGlass = 10, kReach = 20;  // radius of the glass and of its glow
  const int n = std::max(1, w / kPitch);
  float lit = state == 0 ? 0 : part * n;
  if (state == 2) lit = std::max(1.0f, lit);
  const auto level = [&](int i) {  // 0 out .. 8 fully lit
    return i < 0 || i >= n ? 0 : static_cast<int>(lroundf(8 * std::max(0.0f, std::min(1.0f, lit - i))));
  };
  // A bulb with the light of its neighbours, drawn once and kept: there are few different ones.
  static std::map<int, std::vector<uint16_t>> kept;
  for (int i = 0; i < n; i++) {
    const int key = ((state == 2) * 9 + level(i - 1)) * 81 + level(i) * 9 + level(i + 1);
    if (kept.size() > 60 && !kept.count(key)) kept.clear();
    std::vector<uint16_t>& tile = kept[key];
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
          uint16_t c = blend565(skin_->card, body, static_cast<int>(std::min(1.0f, glow) * 80));
          if (d < kGlass + 1) {
            // Glass: a hot middle fading to the bulb's colour, or dark brown when out; then its metal rim.
            const float t = std::min(1.0f, d / kGlass);
            uint16_t g = blend565(blend565(dark, rim, static_cast<int>(t * t * 150)),
                                  blend565(core, body, static_cast<int>(std::min(1.0f, t * 1.35f) * 255)), on);
            g = blend565(g, rim, static_cast<int>(std::max(0.0f, std::min(1.0f, d - kGlass + 1.5f)) * (220 - on / 2)));
            const float shine = sqrtf((dx + 3) * (dx + 3) + (dy + 4) * (dy + 4));
            if (shine < 2.5f) g = blend565(g, 0xFFFF, static_cast<int>((2.5f - shine) / 2.5f * (on > 128 ? 200 : 110)));
            c = d > kGlass ? blend565(c, g, static_cast<int>((kGlass + 1 - d) * 255)) : g;
          }
          tile[py * kPitch + px] = c;
        }
      }
    }
    gfx_->pushImage(x + i * kPitch, mid - kTileH / 2, kPitch, kTileH, reinterpret_cast<const lgfx::rgb565_t*>(tile.data()));
  }
}

// The strip under the overviews: the power of the whole bank and how many batteries answer.
void WideUi::bankStrip(const Model& m, int h) {
  std::vector<float> powers;
  for (const BatteryView& b : m.batteries)
    if (!linkDown(b)) powers.push_back(b.reading.power_w);
  const int n = m.batteries.size(), on = powers.size(), y = kBottom - h;
  card(kMargin, y, kW - 2 * kMargin, h);
  const std::string s = "BANK " + view::netText(powers) + " \xC2\xB7 " +
                        (on == n ? fmt("%d UNITS", n) : fmt("%d OF %d ONLINE", on, n));
  spaced(small(), s, kW / 2, y + (h - small().cap) / 2, skin_->text, 3, 1);
}

void WideUi::meterPairOfCards(const Model& m) {
  constexpr int kCardW = (kW - 3 * kMargin) / 2, kFaceH = 322;
  for (int i = 0; i < 2; i++) {
    const BatteryView& b = m.batteries[i];
    const bool down = linkDown(b);
    const int x = kMargin + i * (kCardW + kMargin), right = x + kCardW;
    addHit(x, kTop, kCardW, kBottom - kTop, Action::OpenDetail, i);
    chargeDial(b, m, x, kTop, kCardW, kFaceH, 5, 20);
    text(small(), view::lookLabel(lookOf(b), b.alerts), x + 26 + kLampW, kTop + 27, kInk);
    text(small(), fit(small(), b.entry.name, 170), right - 26, kTop + 27, kInk, 2);
    if (!down) text(title(), fmt("%d %%", b.reading.soc_pct), right - 26, kTop + kFaceH - 50, kInk, 2);
    finishDial(b, x, kTop, kCardW, kFaceH, x + 26, kTop + 38);

    int y = kTop + kFaceH + 18;
    spaced(title(), view::stateWord(lookOf(b), b.alerts), x + 4, y, skin_->text, 2, 0);
    const view::Estimate e = view::estimate(b.reading);
    if (!down && (e.kind == view::Estimate::Kind::Full || e.kind == view::Estimate::Kind::Left))
      text(small(), chrome::upper(view::estimateText(e)), right - 4, y + 4, skin_->label, 2);
    y += 42;
    const view::Readout r = view::readout(b.reading, b.hasReading, m.unit, false);
    const int w = drums(medium(), r.volts, x + 4, y, 42, 62, down, 0);
    text(small(), "V", x + w + 14, y + 47 - small().cap, skin_->label);
    text(medium(), r.amps + " A", right - 4, y + 15, down ? skin_->grey : skin_->text, 2);
    y += 78;
    text(small(), r.watts + " W \xC2\xB7 " + temperature(b, m.unit), x + 4, y, skin_->label);
    if (b.hasReading && b.reading.cell_count > 0)
      text(small(), fmt("CELLS %.3f - %.3f V", b.reading.cellMinMv() / 1000.0f, b.reading.cellMaxMv() / 1000.0f), right - 4, y,
           !down && b.alerts.isActive(AlertKind::CellSpread) ? skin_->red : skin_->label, 2);
  }
  bankStrip(m, 52);
}

void WideUi::meterGrid(const Model& m) {
  constexpr int kStrip = 46, kGap = 12, kFaceW = (kW - 3 * kMargin) / 2, kFaceH = (kBottom - kTop - kStrip - 2 * kGap) / 2;
  const int n = std::min<int>(m.batteries.size(), kMaxBatteries);
  for (int i = 0; i < kMaxBatteries; i++) {
    const int x = kMargin + i % 2 * (kFaceW + kMargin), y = kTop + i / 2 * (kFaceH + kGap), right = x + kFaceW - 24;
    if (i >= n) {
      card(x, y, kFaceW, kFaceH);
      spaced(small(), "EMPTY SLOT \xC2\xB7 TAP TO PAIR", x + kFaceW / 2, y + kFaceH / 2 - 11, skin_->label, 2, 1);
      addHit(x, y, kFaceW, kFaceH, Action::OpenPair);
      continue;
    }
    const BatteryView& b = m.batteries[i];
    const bool down = linkDown(b);
    addHit(x, y, kFaceW, kFaceH, Action::OpenDetail, i);
    chargeDial(b, m, x, y, kFaceW, kFaceH, 5, 50);
    text(title(), fit(title(), b.entry.name, 170), x + 24 + kLampW, y + 25, kInk);
    const int low = y + kFaceH - kRim - 16 - title().cap;
    if (down) {
      text(title(), "-- V", right, y + 25, kInkSoft, 2);
      text(small(), b.hasReading ? chrome::upper(ageText(b.ageS)) : "NO READING", right, low + 4, kInkSoft, 2);
      finishDial(b, x, y, kFaceW, kFaceH, x + 24, y + 38);
      continue;
    }
    const view::Readout r = view::readout(b.reading, true, m.unit, false);
    text(title(), r.volts + " V", right, y + 25, kInk, 2);
    text(small(), fmt("%d %%", b.reading.soc_pct), right, y + 66, kInkSoft, 2);
    text(title(), r.amps + " A", x + 24, low, kInk);
    text(title(), r.watts + " W", right, low, kInk, 2);
    finishDial(b, x, y, kFaceW, kFaceH, x + 24, y + 38);
  }
  bankStrip(m, kStrip);
}

// The left side of a battery's own screen: the large dial over an ammeter, a voltage counter and power / temperature.
void WideUi::meterPanel(const BatteryView& b, const Model& m, int x, int y, int w, int h) {
  constexpr int kGap = 14, kLowH = 168;
  const bool down = linkDown(b);
  const int faceH = h - kLowH - kGap, right = x + w - 28;
  chargeDial(b, m, x, y, w, faceH, 2, 20);
  text(title(), view::stateWord(lookOf(b), b.alerts), x + 28 + kLampW, y + 29, kInk);
  text(title(), fit(title(), b.entry.name, 190), right, y + 29, kInk, 2);
  const int low = y + faceH - kRim - 20;
  text(small(), b.rssi < 0 ? fmt("BT %d dBm", b.rssi) : "BT --", x + 28, low - 2 * small().cap - 14, kInkSoft);
  if (!down) {
    const view::Estimate e = view::estimate(b.reading);
    if (e.kind == view::Estimate::Kind::Full || e.kind == view::Estimate::Kind::Left)
      text(small(), chrome::upper(view::estimateText(e)), x + 28, low - small().cap, kInkSoft);
    text(medium(), fmt("%d %%", b.reading.soc_pct), right, low - medium().cap, kInk, 2);
  }
  finishDial(b, x, y, w, faceH, x + 28, y + 42);

  const int ly = y + h - kLowH, pw = (w - 2 * kGap) / 3;
  // Ammeter, zero in the middle: the smallest range that holds the current.
  const float amps = down ? 0 : b.reading.current_a;
  int range = 20;
  for (int next : {50, 100, 200, 500})
    if (std::fabs(amps) > range) range = next;
  meterFace(x, ly, pw, kLowH, down);
  const int cx = x + pw / 2, cy = ly + kLowH - kPivotUp, r = std::min(kLowH - kPivotUp - kRim - 16, (pw / 2 - kRim - 12) * 100 / 84);
  for (int i = 0; i <= 10; i++) meterTick(cx, cy, scaleAngle(i / 10.0f), r - (i % 5 == 0 ? 16 : 9), r, i % 5 == 0 ? 1.5f : 1.0f);
  for (int side : {-1, 1}) {
    const float a = side * kHalf * 0.93f;
    text(tag(), std::to_string(range), cx + lroundf(sinf(a) * (r - 32)), cy - lroundf(cosf(a) * (r - 32)) - 9, kInk, 1);
  }
  text(tag(), "0 A", cx, cy - r - 25, kInk, 1);  // above the scale, clear of the needle
  text(tag(), "DIS", x + 16, ly + kLowH - 34, kInkSoft);
  text(tag(), "CHG", x + pw - 16, ly + kLowH - 34, kInkSoft, 2);
  meterLight(x, ly, pw, kLowH, down);
  meterNeedle(cx, cy, r - 2, 20, scaleAngle(0.5f + amps / (2.0f * range)));

  const view::Readout t = view::readout(b.reading, b.hasReading, m.unit, false);
  const int vx = x + pw + kGap, wx = x + w - pw;
  card(vx, ly, pw, kLowH);
  spaced(tag(), "VOLTS D.C.", vx + pw / 2, ly + 22, skin_->label, 3, 1);
  int vw = -3;
  for (char c : t.volts) vw += (c == '.' ? 14 : 46) + 3;
  drums(big(), t.volts, vx + (pw - vw) / 2, ly + 58, 46, 84, down, 0);

  card(wx, ly, pw, kLowH);
  const std::string watts = !b.hasReading ? "--" : b.reading.power_w * b.reading.power_w >= 1e6f ? fmt("%.0f", std::fabs(b.reading.power_w)) : t.watts;
  drums(medium(), watts, wx + pw - 14, ly + 18, 35, 60, down, 2);
  text(tag(), "WATTS", wx + 12, ly + 39, skin_->label);
  const std::string temp = b.hasReading ? fmt("%03d", view::toUnit(view::shownTempC(b.reading, b.alerts.isActive(AlertKind::TempHigh)), m.unit)) : "--";
  drums(medium(), temp, wx + pw - 14, ly + 90, 35, 60, down, 2);
  text(tag(), std::string("TEMP \xC2\xB0") + view::unitLetter(m.unit), wx + 12, ly + 111, skin_->label);
}

}  // namespace bms::ui::wide
