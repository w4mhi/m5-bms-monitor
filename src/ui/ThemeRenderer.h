#pragma once
#include <M5GFX.h>
#include <vector>
#include "ui/UiTypes.h"

namespace bms::ui {

struct Palette;  // Ui.h

// One theme's look: the colours of the shared menus, where content may go, and the theme's own screens.
class ThemeRenderer {
 public:
  virtual ~ThemeRenderer() = default;
  virtual const Palette& palette() const = 0;  // shared menu screens (Settings, Alerts, Pair)
  virtual int contentTop() const = 0;          // first content row
  virtual int contentBottom() const = 0;       // first row below the content
  virtual void drawHeader(lgfx::LovyanGFX& g, const Model& m) const = 0;
  // The battery views. A theme that animates adds each pulsing cell it draws to `pulses`, for drawPulse.
  virtual void drawView(lgfx::LovyanGFX& g, std::vector<Hit>& hits, std::vector<PulseCell>& pulses,
                        const Model& m) const = 0;
  virtual void drawButtonBar(lgfx::LovyanGFX& g, const Model& m) const = 0;
  // The setup screen (setup::draw) in place of the content, and a hit over the content that blocks its taps.
  virtual void drawSetupScreen(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m) const = 0;
  virtual bool animates() const { return false; }
  // A pulse-only frame: redraws the cells drawView put in `pulses` at m.pulse, and nothing else. Only a theme that
  // animates records cells, so only it gets here.
  virtual void drawPulse(lgfx::LovyanGFX&, const std::vector<PulseCell>&, const Model&) const {}
};

}  // namespace bms::ui
