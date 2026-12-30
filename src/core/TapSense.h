#pragma once

namespace bms {

// Finds a tap or a jolt in accelerometer samples: a sudden change against the slow average, which holds gravity.
class TapSense {
 public:
  static constexpr int kTapMg = 40;         // a Tab5 at rest shows about 6 mg of noise
  static constexpr int kSettleSamples = 50;  // ignored at the start, while the average forms

  bool feed(float xMg, float yMg, float zMg);  // true = a tap
  int peakMg() const { return peak_; }         // the largest change so far, after settling

 private:
  float base_[3] = {};
  int seen_ = 0;
  int peak_ = 0;
};

}  // namespace bms
