#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace bms {

struct FoundDevice {
  std::string name;
  std::string mac;  // lower case
  uint8_t addr_type = 0;
  int rssi = 0;
  bool eco = false;
};

// Active scan. Eco-Worthy devices first, then strongest signal.
std::vector<FoundDevice> scanForBatteries(uint32_t durationMs, bool ecoOnly);

}  // namespace bms
