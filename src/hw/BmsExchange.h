#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include "core/EcoWorthyProtocol.h"
#include "hw/BmsClient.h"

namespace bms {

// The conversation with a connected battery, the same over either Bluetooth library.
class BmsExchange {
 public:
  using Write = std::function<bool(const uint8_t*, size_t)>;  // write with response
  void feed(const uint8_t* data, size_t len);                 // from the notify callback (the Bluetooth host task)
  PollError run(const Write& write, BatteryReading& reading);  // sends 0x00, 0x21, 0x22

 private:
  std::mutex mutex_;
  proto::FrameAssembler assembler_;
  PollError exchange(const Write& write, uint8_t cmd, proto::Frame& out);
};

}  // namespace bms
