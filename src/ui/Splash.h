#pragma once
#include <M5GFX.h>
#include <string>

namespace bms::ui::splash {

// Startup screen: the brand logo, the callsign top right and "status · vX.Y.Z" at the bottom.
//
// Two parts so that a boot decodes the logo PNG once: drawLogo paints the whole screen (black, logo, callsign) and
// drawStatus repaints only the strip kStatusTop..kStatusBottom with the status line. drawLogo + drawStatus is
// pixel-identical to draw.
constexpr int kStatusTop = 216;
constexpr int kStatusBottom = 240;
void drawLogo(lgfx::LovyanGFX& g);
void drawStatus(lgfx::LovyanGFX& g, const std::string& status);
void draw(lgfx::LovyanGFX& g, const std::string& status);

}  // namespace bms::ui::splash
