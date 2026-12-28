#pragma once

namespace bms {

// Where the 320x240 picture the themes draw sits on the panel: `scale` times larger, its top left corner at (x, y).
struct ScreenMap {
  static constexpr int kWidth = 320, kHeight = 240;
  int x = 0, y = 0, scale = 1;

  constexpr bool contains(int px, int py) const {
    return px >= x && py >= y && px < x + kWidth * scale && py < y + kHeight * scale;
  }
  // Panel to picture; only meaningful where contains() is true.
  constexpr int toPictureX(int px) const { return (px - x) / scale; }
  constexpr int toPictureY(int py) const { return (py - y) / scale; }
};

}  // namespace bms
