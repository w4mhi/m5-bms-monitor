#pragma once
#include <M5GFX.h>
#include <string>

// 5x7 LED dots, for the Matrix theme on both devices.
namespace bms::ui::retro {

int dotTextW(int pitch, const std::string& s);  // 6 * pitch a character, less the last gap
void dotText(lgfx::LovyanGFX& gfx, int pitch, const std::string& s, int x, int y, uint16_t col);
void dotChar(lgfx::LGFXBase& gfx, int pitch, char ch, int x, int y, uint16_t col);
void ledPanel(lgfx::LovyanGFX& gfx, char ch, int x, int y, int pitch, int pad, uint16_t col, uint16_t unlit);
void ledBar(lgfx::LovyanGFX& gfx, int x, int y, int w, int h, int segs, float part, uint16_t col, uint16_t unlit);

// The dots as a font, so that shared screens can write in them. Capitals are on rows 0 .. 7 * pitch - 1.
struct DotFont final : public lgfx::IFont {
  explicit DotFont(int pitch) : pitch(pitch) {}
  void getDefaultMetric(lgfx::FontMetrics* m) const override;
  bool updateFontMetric(lgfx::FontMetrics* m, uint16_t c) const override;
  size_t drawChar(lgfx::LGFXBase* gfx, int32_t x, int32_t y, uint16_t c, const lgfx::TextStyle* style, lgfx::FontMetrics* m,
                  int32_t& filled_x) const override;
  int pitch;
};

}  // namespace bms::ui::retro
