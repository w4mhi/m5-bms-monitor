// TextFormat.cpp
#include "TextFormat.h"

namespace bms {

std::string ageText(uint32_t s) {
  if (s < 10) return "just now";
  if (s < 60) return std::to_string(s) + " s ago";
  if (s < 3600) return std::to_string(s / 60) + " min ago";
  return std::to_string(s / 3600) + " h ago";
}

static bool continuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

size_t utf8Len(const char* p) {
  size_t n = 1;
  if (static_cast<unsigned char>(*p) >= 0xC0)
    while (n < 4 && continuation(p[n])) n++;
  return n;
}

// Back over up to three continuation bytes; they belong to the character only when a lead byte precedes them.
size_t utf8Prev(const std::string& s, size_t end) {
  if (end == 0) return 0;
  size_t i = end - 1;
  for (int k = 0; k < 3 && i > 0 && continuation(s[i]); k++) i--;
  return static_cast<unsigned char>(s[i]) >= 0xC0 ? i : end - 1;
}

std::string fitText(std::string s, int maxW, const std::function<int(const std::string&)>& width) {
  if (width(s) <= maxW) return s;
  while (utf8Prev(s, s.size()) > 0 && width(s + "..") > maxW) s.erase(utf8Prev(s, s.size()));
  return s + "..";
}

}  // namespace bms
