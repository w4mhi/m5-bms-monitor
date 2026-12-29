#include "ui/wide/Style.h"
#include "ui/SmoothFont.h"
#include "ui/Ui.h"
#include "ui/wide/fonts/orbitron_bold_18.h"
#include "ui/wide/fonts/orbitron_bold_30.h"
#include "ui/wide/fonts/orbitron_medium_100.h"
#include "ui/wide/fonts/orbitron_medium_36.h"
#include "ui/wide/fonts/orbitron_medium_54.h"
#include "ui/wide/fonts/rajdhani_bold_170.h"
#include "ui/wide/fonts/rajdhani_bold_28.h"
#include "ui/wide/fonts/rajdhani_bold_42.h"
#include "ui/wide/fonts/rajdhani_bold_64.h"
#include "ui/wide/fonts/sharetechmono_20.h"
#include "ui/wide/fonts/sharetechmono_26.h"
#include "ui/wide/fonts/sharetechmono_34.h"

namespace bms::ui::wide {

namespace {

bool hudFonts = false;

#define WIDE_FONT(fn, data, base, cap)             \
  const Font& fn() {                               \
    static SmoothFont s(#data, data, sizeof data); \
    static const Font f{s.get(), base, cap};       \
    return f;                                      \
  }
WIDE_FONT(neonTag, kOrbitronBold18, 19, 14)
WIDE_FONT(neonTitle, kOrbitronBold30, 31, 22)
WIDE_FONT(neonSmall, kRajdhaniBold28, 27, 18)
WIDE_FONT(neonMedium, kRajdhaniBold42, 40, 28)
WIDE_FONT(neonBig, kRajdhaniBold64, 60, 42)
WIDE_FONT(neonHuge, kRajdhaniBold170, 159, 110)
WIDE_FONT(hudTag, kShareTechMono20, 18, 14)
WIDE_FONT(hudTitle, kShareTechMono34, 31, 24)
WIDE_FONT(hudSmall, kShareTechMono26, 24, 18)
WIDE_FONT(hudMedium, kOrbitronMedium36, 37, 26)
WIDE_FONT(hudBig, kOrbitronMedium54, 55, 38)
WIDE_FONT(hudHuge, kOrbitronMedium100, 102, 72)
#undef WIDE_FONT

}  // namespace

const Font& tag() { return hudFonts ? hudTag() : neonTag(); }
const Font& title() { return hudFonts ? hudTitle() : neonTitle(); }
const Font& small() { return hudFonts ? hudSmall() : neonSmall(); }
const Font& medium() { return hudFonts ? hudMedium() : neonMedium(); }
const Font& big() { return hudFonts ? hudBig() : neonBig(); }
const Font& huge() { return hudFonts ? hudHuge() : neonHuge(); }

const Skin& skinOf(ThemeId id) {
  // bg, card, edge, button, text, label, accent, rule, green, amber, red, grey, blue, track, hud
  static const Skin kNeon{0x0822, 0x1044, 0x58AA, 0x1886, 0xF77F, 0xBD3B, 0xF95A, 0x58AA,
                          0x3FF1, 0xFE06, 0xF9CB, 0x6B10, 0x4D1F, 0x28C9, false};
  static const Skin kHud{0x0041, 0x0041, 0x09C8, 0x0905, 0xE7BF, 0x7D15, 0x269D, 0x09C8,
                         0x3F4A, 0xFD84, 0xFA69, 0x5B4E, 0x4D1F, 0x09C8, true};
  hudFonts = id != ThemeId::Neon;
  return hudFonts ? kHud : kNeon;
}

uint16_t Skin::level(view::Signal s) const {
  switch (s) {
    case view::Signal::Good: return green;
    case view::Signal::Fair: return amber;
    case view::Signal::Poor: return red;
    case view::Signal::None: break;
  }
  return grey;
}

uint16_t Skin::battery(const BatteryView& b) const { return level(view::socLevel(lookOf(b), b.reading.soc_pct)); }

}  // namespace bms::ui::wide
