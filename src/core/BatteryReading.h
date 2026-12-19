#pragma once
#include <array>
#include <cstdint>

namespace bms {

constexpr int kMaxCells = 24;  // cell slots in a 0x22 reply
constexpr int kTempCount = 6;  // T1..T4, ambient, MOS

struct BatteryReading {
  float voltage_v = 0;
  float current_a = 0;  // assumed positive = charging; confirm under load
  float power_w = 0;
  uint8_t soc_pct = 0;
  uint8_t soh_pct = 0;
  float remaining_ah = 0;
  float full_ah = 0;
  uint16_t cycles = 0;
  std::array<int8_t, kTempCount> temps_c{};
  uint8_t cell_count = 0;
  std::array<uint16_t, kMaxCells> cells_mv{};

  uint16_t cellMinMv() const {
    uint16_t m = 0;
    for (int i = 0; i < cell_count; i++)
      if (m == 0 || cells_mv[i] < m) m = cells_mv[i];
    return m;
  }
  uint16_t cellMaxMv() const {
    uint16_t m = 0;
    for (int i = 0; i < cell_count; i++)
      if (cells_mv[i] > m) m = cells_mv[i];
    return m;
  }
  uint16_t cellSpreadMv() const { return cell_count ? cellMaxMv() - cellMinMv() : 0; }
  int8_t maxTempC() const {
    int8_t m = temps_c[0];
    for (int8_t t : temps_c)
      if (t > m) m = t;
    return m;
  }
};

}  // namespace bms
