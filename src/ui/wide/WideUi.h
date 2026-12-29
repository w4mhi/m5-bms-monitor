#pragma once
#include <M5GFX.h>
#include <string>
#include <vector>
#include "ui/UiTypes.h"

namespace bms::ui::wide {

constexpr int kW = 1280, kH = 720;
constexpr int kHeaderH = 64;             // y 0..63
constexpr int kTop = 76, kBottom = 632;  // content rows kTop .. kBottom - 1
constexpr int kBarY = 644;               // tab bar to the bottom

struct Skin;  // a theme's colours
struct Font;

// The Tab5's screens. Draws a Model into a full-size sprite and sends only the tiles that changed to the panel.
// Every control is a touch area (Hit): the tab bar replaces the Core2's buttons.
class WideUi {
 public:
  WideUi() = default;
  WideUi(const WideUi&) = delete;
  WideUi& operator=(const WideUi&) = delete;
  void begin();
  void render(const Model& m);
  // A frame where only time has passed since the last render(): redraws the header, the blinking marks and the pulsing
  // cells. False when more of the screen depends on the time (an age, a countdown): render() then.
  bool renderTick(const Model& m);
  bool renderPulse(const Model& m);  // redraws only the pulsing battery cells; false without any
  bool hasPulseCells() const { return canvas_ && !pulses_.empty(); }
  void showSplash(const std::string& status);
  Hit hitAt(int x, int y) const;
  M5Canvas* canvas() { return canvas_; }
  bool animates(ThemeId t) const { return t == ThemeId::Neon; }
  static bool shows(ThemeId t) { return t != ThemeId::Classic; }  // Classic is the Core2's only

 private:
  M5Canvas* canvas_ = nullptr;
  lgfx::LovyanGFX* gfx_ = nullptr;  // the sprite, or the display if the sprite could not be allocated
  std::vector<uint16_t> shown_;     // what the panel shows, to find changed tiles
  bool shownValid_ = false;
  bool splashLogoDrawn_ = false;
  std::vector<Hit> hits_;
  std::vector<PulseCell> pulses_;
  const Skin* skin_ = nullptr;

  struct Mark {
    int x, y, w, h;
    uint16_t col;
  };
  std::vector<Mark> downMarks_;  // the blinking discharge marks
  std::string timeText_;         // the ages and countdowns below the header, as last drawn

  void push(int x = 0, int y = 0, int w = kW, int h = kH);  // the changed tiles in that area
  static std::string timeText(const Model& m);
  void addHit(int x, int y, int w, int h, Action a, int arg = 0) { hits_.push_back({x, y, w, h, a, arg}); }

  // Text with its capitals' top row at capTop. align: 0 left of x, 1 centred on x, 2 ending at x. Returns the width.
  int textW(const Font& f, const std::string& s);
  int text(const Font& f, const std::string& s, int x, int capTop, uint16_t col, int align = 0);
  std::string fit(const Font& f, const std::string& s, int maxW);
  void button(int x, int y, int w, int h, const std::string& label, Action a, int arg = 0);
  void button(int x, int y, int w, int h, const std::string& label, Action a, int arg, uint16_t edge, uint16_t col);
  void card(int x, int y, int w, int h);
  int pill(const BatteryView& b, const std::string& s, int right, int y);  // ends at `right`; returns its width
  void battery(const BatteryView& b, const Model& m, int x, int y, int w, int h, bool vertical);
  void pulseCell(const PulseCell& c, int level);
  int soc(const BatteryView& b, bool blinkOn, int x, int capTop, bool large);
  void directionMark(const BatteryView& b, bool blinkOn, int x, int y, int w, int h);
  void value(const BatteryView& b, const Model& m, int which, int x, int y);
  void cells(const BatteryView& b, const Model& m, int x, int y, int w, int h, int cols);
  void stats(const BatteryView& b, int x, int y, int w);

  void drawHeader(const Model& m);
  void drawBar(const Model& m);
  void drawEmpty();
  void drawPairOfCards(const Model& m);
  void drawGrid(const Model& m);
  void neonBatteryPanel(const BatteryView& b, const Model& m, int width);
  void drawDetail(const Model& m, int idx);
  void drawSettings(const Model& m);
  void drawPair(const Model& m);
  void drawSetup(const Model& m);
  // Meter (WideMeter.cpp)
  int spaced(const Font& f, const std::string& s, int x, int capTop, uint16_t col, int extra, int align);
  void meterArc(int cx, int cy, float r0, float r1, float a0, float a1, uint16_t col, uint16_t face);
  uint16_t meterFace(int x, int y, int w, int h, bool dull);  // returns the face's colour
  void meterTick(int cx, int cy, float a, int r0, int r1, float halfWidth);
  void meterNeedle(int cx, int cy, int len, int hub, float a);
  void chargeDial(const BatteryView& b, const Model& m, int x, int y, int w, int h, int minor, int labels);
  void meterLight(int x, int y, int w, int h, bool dull);
  void finishDial(const BatteryView& b, int x, int y, int w, int h, int lampX, int lampMid);
  void meterLamp(const BatteryView& b, int x, int mid);
  int drums(const Font& f, const std::string& s, int x, int y, int bw, int bh, bool dim, int align);
  void meterBulbs(int x, int mid, int w, float part, int state);
  void bankStrip(const Model& m, int h);
  void meterPairOfCards(const Model& m);
  void meterGrid(const Model& m);
  void meterPanel(const BatteryView& b, const Model& m, int x, int y, int w, int h);
  // Nixie (WideNixie.cpp)
  int glowText(const Font& f, const std::string& s, int x, int capTop, uint16_t bg, bool red, int align);
  void tube(int x, int y, int w, int h, char ch, bool lit, bool red);
  void neonPoint(int x, int y, int h, bool lit);
  void tubeBoard(int x, int y, int w);
  int tubes(const std::string& s, int x, int y, int w, int h, bool lit, bool red);
  int chargeTubes(const BatteryView& b, int x, int y, int w, int h, int pw, int ph);
  void signTube(const BatteryView& b, int x, int y, int w, int h);
  void neonBar(int x, int y, int w, int h, float part, int state);
  void nixiePairOfCards(const Model& m);
  void nixieGrid(const Model& m);
  void nixiePanel(const BatteryView& b, const Model& m, int x0, int y, int w0, int h);
  // Matrix (WideMatrix.cpp)
  int dotTextW(const Font& f, const std::string& s);
  void dotText(const Font& f, const std::string& s, int x, int y, uint16_t col);
  uint16_t matrixColour(const BatteryView& b) const;
  void ledPanel(char ch, int x, int y, int pitch, uint16_t col);
  void chargePanels(const BatteryView& b, int x, int y, int pitch);
  void ledBar(int x, int y, int w, int h, int segs, float part, uint16_t col);
  void matrixPairOfCards(const Model& m);
  void matrixRows(const Model& m);
  void matrixPanel(const BatteryView& b, const Model& m, int x0, int y, int w0, int h);
  // HUD (WideHud.cpp)
  void hudPanel(int x, int y, int w, int h, uint16_t col);
  void gauge(int cx, int cy, int r, int thick, int socPct, uint16_t col);
  void socGauge(const BatteryView& b, bool blinkOn, int cx, int cy, int r, int thick);
  int hudState(const BatteryView& b, int right, int capTop);
  void hudInfo(const BatteryView& b, int x, int capTop, bool centred);
  void hudValue(const std::string& label, const std::string& num, const std::string& unit, uint16_t col, int x, int y, int room);
  void hudValues(const BatteryView& b, const Model& m, int x, int y, int pitch, int room);
  void hudTime(const BatteryView& b, int x, int y, int room);
  void hudPairOfCards(const Model& m);
  void hudGrid(const Model& m);
  void hudGaugePanel(const BatteryView& b, const Model& m, int x, int y, int w, int h);
  void row(int x, int y, int w, const char* label, const std::string& value, Action down, Action up, int arg = 0);
  void toggle(int x, int y, int w, const char* label, bool on, Action a);
};

}  // namespace bms::ui::wide
