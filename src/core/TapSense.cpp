#include "TapSense.h"
#include <algorithm>
#include <cmath>

namespace bms {

bool TapSense::feed(float xMg, float yMg, float zMg) {
  const float v[3] = {xMg, yMg, zMg};
  float change = 0;
  for (int i = 0; i < 3; i++) {
    if (seen_ == 0) base_[i] = v[i];
    change = std::max(change, std::fabs(v[i] - base_[i]));
    base_[i] += (v[i] - base_[i]) * 0.1f;
  }
  if (seen_ < kSettleSamples) {
    seen_++;
    return false;
  }
  peak_ = std::max(peak_, static_cast<int>(change));
  return change >= kTapMg;
}

}  // namespace bms
