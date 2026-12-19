// WifiManager.h
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "core/Settings.h"

namespace bms {

class WifiManager {
 public:
  // Scans, then tries known networks strongest first. Blocks up to timeoutMs.
  static void initRadio();  // no flash credential cache, no auto-reconnect; call before any WiFi.mode/begin
  bool connect(const std::vector<WifiEntry>& known, uint32_t timeoutMs);
  bool connected() const;
  std::string ssid() const;
  std::string ip() const;  // "" when offline
  int rssi() const;  // 0 when not connected
  void off();
};

}  // namespace bms
