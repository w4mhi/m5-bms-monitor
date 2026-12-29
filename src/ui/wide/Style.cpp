#include "ui/wide/Style.h"
#include "ui/SmoothFont.h"
#include "ui/Ui.h"
#include "ui/wide/fonts/barlow_condensed_24.h"
#include "ui/wide/fonts/barlow_condensed_30.h"
#include "ui/wide/fonts/barlow_condensed_36.h"
#include "ui/wide/fonts/barlow_condensed_46.h"
#include "ui/wide/fonts/barlow_condensed_64.h"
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

enum class Fonts : uint8_t { Neon, Hud, Meter };
Fonts fonts = Fonts::Neon;

const Font& pick(const Font& (*neon)(), const Font& (*hud)(), const Font& (*meter)()) {
  return fonts == Fonts::Hud ? hud() : fonts == Fonts::Meter ? meter() : neon();
}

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
WIDE_FONT(meterTag, kBarlowCondensed24, 24, 18)
WIDE_FONT(meterTitle, kBarlowCondensed36, 36, 26)
WIDE_FONT(meterSmall, kBarlowCondensed30, 30, 22)
WIDE_FONT(meterMedium, kBarlowCondensed46, 46, 32)
WIDE_FONT(meterBig, kBarlowCondensed64, 64, 45)
#undef WIDE_FONT

}  // namespace

const Font& tag() { return pick(neonTag, hudTag, meterTag); }
const Font& title() { return pick(neonTitle, hudTitle, meterTitle); }
const Font& small() { return pick(neonSmall, hudSmall, meterSmall); }
const Font& medium() { return pick(neonMedium, hudMedium, meterMedium); }
const Font& big() { return pick(neonBig, hudBig, meterBig); }
const Font& huge() { return pick(neonHuge, hudHuge, meterBig); }

const Skin& skinOf(ThemeId id) {
  // bg, card, edge, button, text, label, accent, rule, green, amber, red, grey, blue, track, hud, meter
  static const Skin kNeon{0x0822, 0x1044, 0x58AA, 0x1886, 0xF77F, 0xBD3B, 0xF95A, 0x58AA,
                          0x3FF1, 0xFE06, 0xF9CB, 0x6B10, 0x4D1F, 0x28C9, false, false};
  static const Skin kHud{0x0041, 0x0041, 0x09C8, 0x0905, 0xE7BF, 0x7D15, 0x269D, 0x09C8,
                         0x3F4A, 0xFD84, 0xFA69, 0x5B4E, 0x4D1F, 0x09C8, true, false};
  static const Skin kMeter{0x18A2, 0x2903, 0x39A5, 0x3985, 0xEF19, 0xA4B0, 0xE547, 0x39A5, 0x3D69, 0xED04, 0xE227, 0x7B8C, 0xADF9, 0x49E6, false, true};
  fonts = id == ThemeId::Neon ? Fonts::Neon : id == ThemeId::Meter ? Fonts::Meter : Fonts::Hud;
  return id == ThemeId::Neon ? kNeon : id == ThemeId::Meter ? kMeter : kHud;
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
