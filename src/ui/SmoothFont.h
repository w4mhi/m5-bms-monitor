#pragma once
#include <Arduino.h>
#include <M5GFX.h>

namespace bms::ui {

// A VLW font from flash. If it does not load (or has no glyphs) the built-in 8x16 font stands in, so a bad font
// never crashes the draw code.
struct SmoothFont {
  lgfx::PointerWrapper data;
  lgfx::VLWfont font;
  bool ok;
  SmoothFont(const char* name, const uint8_t* p, uint32_t n) : data(p, n) {
    ok = font.loadFont(&data) && font.gCount > 0;
    if (!ok) Serial.printf("font %s failed\n", name);
  }
  const lgfx::IFont* get() { return ok ? static_cast<const lgfx::IFont*>(&font) : &fonts::AsciiFont8x16; }
};

}  // namespace bms::ui
