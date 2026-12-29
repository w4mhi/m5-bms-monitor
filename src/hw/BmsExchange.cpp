#include "BmsExchange.h"
#include <Arduino.h>

namespace bms {
namespace {
constexpr uint32_t kReplyTimeoutMs = 3000;
}  // namespace

const char* pollErrorCode(PollError e) {
  switch (e) {
    case PollError::None: return "ok";
    case PollError::ConnectFailed: return "not_found";
    case PollError::NoService: return "no_service";
    case PollError::Timeout: return "timeout";
    case PollError::BadFrame: return "bad_checksum";
  }
  return "error";
}

void BmsExchange::feed(const uint8_t* data, size_t len) {
  std::lock_guard<std::mutex> lock(mutex_);
  assembler_.feed(data, len);
}

PollError BmsExchange::exchange(const Write& write, uint8_t cmd, proto::Frame& out) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    assembler_.reset();
  }
  const auto req = proto::buildRequest(cmd);
  if (!write(req.data(), req.size())) return PollError::Timeout;
  const uint32_t start = millis();
  while (millis() - start < kReplyTimeoutMs) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (assembler_.complete()) {
        const auto status = assembler_.result(out);
        if (status != proto::ParseStatus::Ok) return PollError::BadFrame;
        if (out.cmd == cmd) return PollError::None;
        assembler_.reset();  // a late reply to an earlier command; keep waiting
      }
    }
    delay(20);
  }
  return PollError::Timeout;
}

PollError BmsExchange::run(const Write& write, BatteryReading& reading) {
  proto::Frame frame;
  exchange(write, proto::kCmdHandshake, frame);  // the battery echoes it; a missing echo is harmless
  PollError e = exchange(write, proto::kCmdInfo, frame);
  if (e != PollError::None) return e;
  if (!proto::decodeInfo(frame.payload, reading)) return PollError::BadFrame;
  e = exchange(write, proto::kCmdCells, frame);
  if (e != PollError::None) return e;
  proto::decodeCells(frame.payload, reading);
  return PollError::None;
}

}  // namespace bms
