#include "ui/SetupScreen.h"
#include <algorithm>
#include <cctype>
#include <climits>
#include <string>
#include <vector>
#include "core/TextFormat.h"
#include "core/WebSetup.h"
#include "ui/Chrome.h"

namespace bms::ui::setup {

namespace {

constexpr int kQrX = 8;        // the white square's left edge
constexpr int kSide = 136;     // the white square
constexpr int kQrInset = 4;    // qrcode() paints its own white square, 128 px, this far inside it
// 29 x 29 modules: qrcode() makes each 128 / 29 = 4 px and centres them, 6 px in, so the quiet zone is 10 px
// (2.5 modules). Version 3 at ECC low holds 53 bytes: the hotspot's text is 43, the home URL at most 37. qrcode()
// would take the next version for a longer one (33 modules of 3 px).
constexpr uint8_t kQrVersion = 3;
constexpr int kColX = 156;     // the text column: x 156..313
constexpr int kColW = 158;
constexpr int kFirstCap = 13;  // the first line's caps start this many rows below the content top
constexpr int kLastCap = 15;   // the countdown's caps end this many rows above the content bottom
constexpr int kLineGap = 8;    // rows between the caps of two lines of a group
constexpr int kGroupGap = 16;  // before a new group
constexpr int kBigGap = 12;    // below a large line: the title, the code

int width(lgfx::LovyanGFX& g, const Font& f, const std::string& s) {
  g.setFont(f.font);
  g.setTextSize(f.size);
  const int w = f.extra != 0 ? chrome::spacedWidth(g, s.c_str(), f.extra) : g.textWidth(s.c_str());
  g.setTextSize(1);
  return w + (f.strike ? 1 : 0);
}

void put(lgfx::LovyanGFX& g, const Font& f, const std::string& s, int x, int capTop, uint16_t col) {
  g.setFont(f.font);
  g.setTextSize(f.size);
  g.setTextColor(col);  // no background colour: smooth glyph edges blend with the background
  g.setTextDatum(top_left);
  const int top = capTop - f.capTop;
  for (int k = 0; k < (f.strike ? 4 : 1); k++) {
    if (f.extra != 0) chrome::spaced(g, s.c_str(), x + k % 2, top + k / 2, f.extra);
    else g.drawString(s.c_str(), x + k % 2, top + k / 2);
  }
  g.setTextSize(1);
}

struct Line {
  const Font* font;
  std::string text;
  uint16_t col;
  int gap;  // rows between the caps of the line above and this line's
};

class Column {
 public:
  Column(lgfx::LovyanGFX& g, const Style& s) : g_(g), s_(s) {}

  void title(const std::string& t) { add(*s_.title, cased(t), s_.titleCol, 0); }
  void value(const std::string& t, int gap) { add(s_.value, t, s_.valueCol, gap); }

  // One line, or, wider than the column, two lines broken at the space that makes the wider of them narrowest
  // (Neon's SCAN WITH YOUR PHONE).
  void label(const std::string& sentence, int gap) {
    const std::string t = cased(sentence);
    size_t cut = std::string::npos;
    if (width(g_, s_.label, t) > kColW) {
      int best = INT_MAX;
      for (size_t i = t.find(' '); i != std::string::npos; i = t.find(' ', i + 1)) {
        const int w = std::max(width(g_, s_.label, t.substr(0, i)), width(g_, s_.label, t.substr(i + 1)));
        if (w < best) {
          best = w;
          cut = i;
        }
      }
    }
    if (cut == std::string::npos) {
      add(s_.label, t, s_.labelCol, gap);
      return;
    }
    add(s_.label, t.substr(0, cut), s_.labelCol, gap);
    add(s_.label, t.substr(cut + 1), s_.labelCol, kLineGap);
  }

  // The grouped code in the first big font where the same groups of the widest digit fit: the same size for every
  // code. '8' is a widest digit in each theme's big fonts.
  void code(const std::string& secret, int gap) {
    const std::string t = websetup::groupCode(secret);
    std::string widest = t;
    for (char& c : widest)
      if (std::isdigit(static_cast<unsigned char>(c))) c = '8';
    int i = 0;
    while (i + 1 < s_.bigCount && width(g_, s_.big[i], widest) > kColW) i++;
    add(s_.big[i], t, s_.valueCol, gap);
  }

  // Top to bottom from the caps row `cap`; any line still wider than the column is cut with "..".
  void draw(int cap) const {
    for (const Line& l : lines_) {
      cap += l.gap;
      put(g_, *l.font, fit(*l.font, l.text), kColX, cap, l.col);
      cap += l.font->capH;
    }
  }

  void bottomLabel(const std::string& t, int capBottom) const {
    put(g_, s_.label, fit(s_.label, cased(t)), kColX, capBottom - s_.label.capH + 1, s_.labelCol);
  }

 private:
  lgfx::LovyanGFX& g_;
  const Style& s_;
  std::vector<Line> lines_;

  std::string cased(const std::string& sentence) const { return s_.upper ? chrome::upper(sentence) : sentence; }
  void add(const Font& f, const std::string& t, uint16_t col, int gap) { lines_.push_back({&f, t, col, gap}); }
  std::string fit(const Font& f, const std::string& t) const {
    return bms::fitText(t, kColW, [&](const std::string& s) { return width(g_, f, s); });
  }
};

}  // namespace

const char* title(websetup::Mode mode) {
  switch (mode) {
    case websetup::Mode::Home: return "Web setup";
    case websetup::Mode::Hotspot: return "Setup hotspot";
    case websetup::Mode::Off: break;
  }
  return "";
}

void draw(lgfx::LovyanGFX& g, const SetupView& v, const Style& s, int top, int bottom) {
  const int y = top + (bottom - top - kSide) / 2;
  if (s.frame) s.frame(g, kQrX, y, kSide);
  g.fillRect(kQrX, y, kSide, kSide, TFT_WHITE);
  g.qrcode(v.qr.c_str(), kQrX + kQrInset, y + kQrInset, kSide - 2 * kQrInset, kQrVersion);

  Column col(g, s);
  int gap = 0;  // the first line's
  if (s.title) {
    col.title(title(v.mode));
    gap = kBigGap;
  }
  if (v.mode == websetup::Mode::Home) {
    col.label("Scan with your phone", gap);
    col.label("Or open", kLineGap);
    col.value(v.address, kLineGap);
    col.label("Code", kGroupGap);
    col.code(v.secret, kLineGap);
  } else {
    col.label("Scan to join, or join", gap);
    col.value(websetup::kHotspotName, kLineGap);
    col.label("Password", kGroupGap);
    col.code(v.secret, kLineGap);
    col.label("Then open " + v.address, kBigGap);
  }
  col.draw(top + kFirstCap);
  col.bottomLabel("Closes in " + websetup::countdown(v.msLeft), bottom - 1 - kLastCap);
}

}  // namespace bms::ui::setup
