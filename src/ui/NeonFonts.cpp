#include <Arduino.h>
#include "ui/NeonFonts.h"
#include "ui/fonts/orbitron_bold_11.h"
#include "ui/fonts/orbitron_bold_16.h"
#include "ui/fonts/rajdhani_bold_17.h"
#include "ui/fonts/rajdhani_bold_24.h"
#include "ui/fonts/rajdhani_bold_44.h"
#include "ui/fonts/rajdhani_bold_80.h"

namespace bms::ui::neon {

namespace {

// A VLW font from flash. If it does not load (or has no glyphs) the built-in 8x16 font stands in, so a bad font
// never crashes the draw code.
struct Smooth {
  lgfx::PointerWrapper data;
  lgfx::VLWfont font;
  bool ok;
  Smooth(const char* name, const uint8_t* p, uint32_t n) : data(p, n) {
    ok = font.loadFont(&data) && font.gCount > 0;
    if (!ok) Serial.printf("font %s failed\n", name);
  }
  const lgfx::IFont* get() { return ok ? static_cast<const lgfx::IFont*>(&font) : &fonts::AsciiFont8x16; }
};

}  // namespace

const lgfx::IFont* titleFont() { static Smooth f("OrbitronBold16", kOrbitronBold16, sizeof kOrbitronBold16); return f.get(); }
const lgfx::IFont* tagFont() { static Smooth f("OrbitronBold11", kOrbitronBold11, sizeof kOrbitronBold11); return f.get(); }
const lgfx::IFont* valueFont() { static Smooth f("RajdhaniBold24", kRajdhaniBold24, sizeof kRajdhaniBold24); return f.get(); }
const lgfx::IFont* smallFont() { static Smooth f("RajdhaniBold17", kRajdhaniBold17, sizeof kRajdhaniBold17); return f.get(); }
const lgfx::IFont* socFont() { static Smooth f("RajdhaniBold44", kRajdhaniBold44, sizeof kRajdhaniBold44); return f.get(); }
const lgfx::IFont* socBigFont() { static Smooth f("RajdhaniBold80", kRajdhaniBold80, sizeof kRajdhaniBold80); return f.get(); }

}  // namespace bms::ui::neon
