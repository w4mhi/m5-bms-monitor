#include "core/FrameStats.h"

namespace bms {

void FrameStats::add(uint32_t ms) {
  ms_[next_] = ms;
  next_ = (next_ + 1) % kFrames;
  if (count_ < kFrames) count_++;
}

uint32_t FrameStats::max() const {
  uint32_t m = 0;
  for (size_t i = 0; i < count_; i++)
    if (ms_[i] > m) m = ms_[i];
  return m;
}

}  // namespace bms
