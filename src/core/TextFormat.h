// TextFormat.h
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace bms {
std::string ageText(uint32_t seconds);  // "just now", "45 s ago", "3 min ago", "2 h ago"

// Bytes in the UTF-8 character at p (1 for ASCII or a stray byte; at most 4).
size_t utf8Len(const char* p);
// Start of the UTF-8 character that ends at byte `end` of s (0 when end is 0), stepping back as utf8Len steps forward.
size_t utf8Prev(const std::string& s, size_t end);
// s as is when width(s) <= maxW; else s cut by whole UTF-8 characters until s + ".." fits, keeping at least one
// character, and the "..". `width` measures a string in the caller's font.
std::string fitText(std::string s, int maxW, const std::function<int(const std::string&)>& width);
}
