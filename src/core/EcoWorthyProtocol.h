#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "BatteryReading.h"

namespace bms::proto {

constexpr const char* kServiceUuid = "00000001-0000-1000-8000-00805f9b34fb";
constexpr const char* kWriteUuid = "00000002-0000-1000-8000-00805f9b34fb";
constexpr const char* kNotifyUuid = "00000003-0000-1000-8000-00805f9b34fb";

constexpr uint8_t kCmdHandshake = 0x00;
constexpr uint8_t kCmdInfo = 0x21;
constexpr uint8_t kCmdCells = 0x22;

std::vector<uint8_t> buildRequest(uint8_t cmd);

enum class ParseStatus { Ok, Incomplete, BadHeader, BadChecksum };

struct Frame {
  uint8_t cmd = 0;
  std::vector<uint8_t> payload;
};

ParseStatus parseFrame(const uint8_t* data, size_t len, Frame& out);

bool decodeInfo(const std::vector<uint8_t>& payload, BatteryReading& r);
bool decodeCells(const std::vector<uint8_t>& payload, BatteryReading& r);

bool looksLikeEcoWorthy(const std::string& name, bool advertisesService);

// Collects notification chunks until one whole frame is buffered.
class FrameAssembler {
 public:
  void reset() { buf_.clear(); }
  void feed(const uint8_t* data, size_t len);
  bool complete() const;
  ParseStatus result(Frame& out) const { return parseFrame(buf_.data(), buf_.size(), out); }
  size_t size() const { return buf_.size(); }

 private:
  std::vector<uint8_t> buf_;
};

}  // namespace bms::proto
