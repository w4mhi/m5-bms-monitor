#include "core/Color565.h"
#include <algorithm>

namespace bms {

uint16_t blend565(uint16_t from, uint16_t to, int t255) {
  const int t = std::max(0, std::min(255, t255));
  auto mix = [t](int a, int b) { return (a * (255 - t) + b * t + 127) / 255; };
  const int r = mix(from >> 11, to >> 11);
  const int g = mix((from >> 5) & 0x3F, (to >> 5) & 0x3F);
  const int b = mix(from & 0x1F, to & 0x1F);
  return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

}  // namespace bms
