#pragma once
#include <cstddef>
#include <cstdint>

namespace bms {

// Render times of the last kFrames frames: the newest, and the slowest of them.
class FrameStats {
 public:
  static constexpr size_t kFrames = 16;
  void add(uint32_t ms);
  uint32_t last() const { return count_ ? ms_[(next_ + kFrames - 1) % kFrames] : 0; }
  uint32_t max() const;  // 0 before the first frame

 private:
  uint32_t ms_[kFrames] = {};
  size_t next_ = 0;
  size_t count_ = 0;
};

}  // namespace bms
