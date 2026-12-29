#pragma once
#include "core/BatteryReading.h"
#include "core/Settings.h"

namespace bms {

enum class PollError { None, ConnectFailed, NoService, Timeout, BadFrame };
const char* pollErrorCode(PollError e);  // CSV status: ok, not_found, no_service, timeout, bad_checksum

struct PollResult {
  PollError error = PollError::None;
  BatteryReading reading;
  int8_t rssi = 0;
};

void beginBluetooth();

// Connects, sends 0x00, 0x21, 0x22, disconnects. Blocks; about 25 s at worst (Tab5: about 35 s).
PollResult pollBattery(const BatteryEntry& battery);

}  // namespace bms
