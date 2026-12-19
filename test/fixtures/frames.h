#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Captured from the real batteries on 2026-12-17 (tools/captures/2026-12-17.json).
namespace fixtures {
inline const char* kInfo1A2B = "aa211a26340000000000006364b24d0000204e00000000151a1a1a161a5c03";
inline const char* kCells1A2B =
    "aa2230040d110d0f0d030d"
    "0000000000000000000000000000000000000000"
    "0000000000000000000000000000000000000000"
    "ad00";
inline const char* kInfo3C4D = "aa211a94340000000000006364bc4d0000204e00000000151a1a1a161ad403";
inline const char* kCells3C4D =
    "aa22302e0d2d0d280d130d"
    "0000000000000000000000000000000000000000"
    "0000000000000000000000000000000000000000"
    "1c01";

inline std::vector<uint8_t> hex(const std::string& s) {
  std::vector<uint8_t> out;
  for (size_t i = 0; i + 1 < s.size(); i += 2)
    out.push_back(static_cast<uint8_t>(std::stoul(s.substr(i, 2), nullptr, 16)));
  return out;
}
}  // namespace fixtures
