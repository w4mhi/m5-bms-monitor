#pragma once
#include "ui/ThemeRenderer.h"

namespace bms::ui {

class Ui;

// Today's Classic screens, drawn by Ui's own (private) functions. Classic has no button bar, apart from the setup
// screen's Close.
class ClassicRenderer final : public ThemeRenderer {
 public:
  explicit ClassicRenderer(Ui& ui) : ui_(&ui) {}
  const Palette& palette() const override;
  int contentTop() const override;
  int contentBottom() const override;
  void drawHeader(lgfx::LovyanGFX& g, const Model& m) const override;
  void drawView(lgfx::LovyanGFX& g, std::vector<Hit>& hits, std::vector<PulseCell>& pulses,
                const Model& m) const override;
  void drawButtonBar(lgfx::LovyanGFX& g, const Model& m) const override;
  void drawSetupScreen(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m) const override;

 private:
  Ui* ui_;
};

}  // namespace bms::ui
