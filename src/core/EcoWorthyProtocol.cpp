#include "EcoWorthyProtocol.h"
#include <cctype>

namespace bms::proto {
namespace {

uint16_t checksum(const uint8_t* data, size_t len) {
  uint32_t sum = 0;
  for (size_t i = 0; i < len; i++) sum += data[i];
  return static_cast<uint16_t>(sum & 0xFFFF);
}

int32_t readI32(const uint8_t* p) {
  return static_cast<int32_t>(static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
                              (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24));
}

uint16_t readU16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }

}  // namespace

std::vector<uint8_t> buildRequest(uint8_t cmd) {
  const uint8_t body[2] = {cmd, 0};
  const uint16_t cs = checksum(body, 2);
  return {0xAA, cmd, 0x00, static_cast<uint8_t>(cs & 0xFF), static_cast<uint8_t>(cs >> 8)};
}

ParseStatus parseFrame(const uint8_t* data, size_t len, Frame& out) {
  if (len < 1) return ParseStatus::Incomplete;
  if (data[0] != 0xAA) return ParseStatus::BadHeader;
  if (len < 3) return ParseStatus::Incomplete;
  const size_t n = data[2];
  if (len < n + 5) return ParseStatus::Incomplete;
  if (checksum(data + 1, n + 2) != readU16(data + 3 + n)) return ParseStatus::BadChecksum;
  out.cmd = data[1];
  out.payload.assign(data + 3, data + 3 + n);
  return ParseStatus::Ok;
}

bool decodeInfo(const std::vector<uint8_t>& p, BatteryReading& r) {
  if (p.size() < 26) return false;
  const uint8_t* d = p.data();
  r.voltage_v = readI32(d) / 1000.0f;
  r.current_a = readI32(d + 4) / 1000.0f;
  r.power_w = r.voltage_v * r.current_a;
  r.soc_pct = d[8];
  r.soh_pct = d[9];
  r.remaining_ah = readI32(d + 10) / 1000.0f;
  r.full_ah = readI32(d + 14) / 1000.0f;
  r.cycles = readU16(d + 18);
  for (int i = 0; i < kTempCount; i++) r.temps_c[i] = static_cast<int8_t>(d[20 + i]);
  return true;
}

bool decodeCells(const std::vector<uint8_t>& p, BatteryReading& r) {
  size_t start = 0;
  size_t count = p.size() / 2;
  if (p.size() % 2 == 1) {  // some firmware puts the cell count first
    start = 1;
    count = p[0];
    if (1 + count * 2 > p.size()) count = (p.size() - 1) / 2;
  }
  r.cell_count = 0;
  r.cells_mv.fill(0);
  for (size_t i = 0; i < count && r.cell_count < kMaxCells; i++) {
    const uint16_t mv = readU16(p.data() + start + i * 2);
    if (mv > 1000 && mv < 5000) r.cells_mv[r.cell_count++] = mv;
  }
  return r.cell_count > 0;
}

bool looksLikeEcoWorthy(const std::string& name, bool advertisesService) {
  if (advertisesService) return true;
  std::string up;
  for (char c : name) up += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return up.rfind("ECO", 0) == 0 || up.rfind("DCH", 0) == 0 || up.rfind("BMS", 0) == 0;
}

void FrameAssembler::feed(const uint8_t* data, size_t len) {
  if (len == 0) return;
  if (buf_.empty() && data[0] != 0xAA) return;  // wait for a frame start
  buf_.insert(buf_.end(), data, data + len);
}

bool FrameAssembler::complete() const {
  return buf_.size() >= 3 && buf_.size() >= static_cast<size_t>(buf_[2]) + 5;
}

}  // namespace bms::proto
