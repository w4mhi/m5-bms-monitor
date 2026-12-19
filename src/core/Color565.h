#pragma once
#include <cstdint>

namespace bms {
// Linear per-channel mix of two RGB565 colours: t255 = 0 gives `from`, 255 gives `to` (clamped).
uint16_t blend565(uint16_t from, uint16_t to, int t255);
}  // namespace bms
