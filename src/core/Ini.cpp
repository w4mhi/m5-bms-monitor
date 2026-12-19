#include "Ini.h"
#include <cctype>
#include <sstream>

namespace bms {
namespace {

std::string trim(const std::string& s) {
  size_t b = 0, e = s.size();
  while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) b++;
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) e--;
  return s.substr(b, e - b);
}

bool iequals(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++)
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
  return true;
}

// "value", "  value ; comment", or "\"quoted ; value\"". A quoted value runs to the
// LAST '"' so that it can contain quotes; anything after that quote is a comment.
std::string parseValue(const std::string& raw) {
  const std::string v = trim(raw);
  if (!v.empty() && v.front() == '"') {
    const size_t close = v.rfind('"');
    if (close > 0) return v.substr(1, close - 1);
  }
  for (size_t i = 1; i < v.size(); i++)
    if (v[i] == ';' && std::isspace(static_cast<unsigned char>(v[i - 1]))) return trim(v.substr(0, i));
  return v;
}

// A line break inside a key or value would start a new line, and so possibly a new section or key, in the file.
std::string singleLine(std::string s) {
  for (char& c : s)
    if (c == '\r' || c == '\n') c = ' ';
  return s;
}

std::string formatValue(const std::string& v) {
  if (v.empty()) return v;
  const bool quote = std::isspace(static_cast<unsigned char>(v.front())) ||
                     std::isspace(static_cast<unsigned char>(v.back())) || v.front() == '"' ||
                     v.find(';') != std::string::npos || v.find('#') != std::string::npos;
  return quote ? "\"" + v + "\"" : v;
}

}  // namespace

Ini Ini::parse(const std::string& text) {
  Ini ini;
  // Skip a leading UTF-8 byte-order mark (Notepad on Windows writes one).
  const std::string bom("\xEF\xBB\xBF", 3);
  const size_t start = text.compare(0, bom.size(), bom) == 0 ? bom.size() : 0;
  std::istringstream in(text.substr(start));
  std::string line;
  std::string section;
  while (std::getline(in, line)) {
    const std::string t = trim(line);
    if (t.empty() || t[0] == ';' || t[0] == '#') continue;
    if (t.front() == '[') {
      const size_t close = t.find(']');
      section = trim(t.substr(1, close == std::string::npos ? std::string::npos : close - 1));
      if (!ini.find(section)) ini.sections_.push_back({section, {}});
      continue;
    }
    const size_t eq = t.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = trim(t.substr(0, eq));
    if (!key.empty()) ini.set(section, key, parseValue(t.substr(eq + 1)));
  }
  return ini;
}

std::string Ini::serialize() const {
  std::string out = "; BMS Monitor settings. The device rewrites this file and does not keep comments.\n";
  if (const Section* global = find("")) {
    out += "\n";
    for (const auto& kv : global->entries) out += kv.first + " = " + formatValue(kv.second) + "\n";
  }
  for (const auto& s : sections_) {
    if (s.name.empty()) continue;
    out += "\n[" + s.name + "]\n";
    for (const auto& kv : s.entries) out += kv.first + " = " + formatValue(kv.second) + "\n";
  }
  return out;
}

Ini::Section* Ini::find(const std::string& name) {
  for (auto& s : sections_)
    if (iequals(s.name, name)) return &s;
  return nullptr;
}

const Ini::Section* Ini::find(const std::string& name) const {
  for (const auto& s : sections_)
    if (iequals(s.name, name)) return &s;
  return nullptr;
}

bool Ini::hasSection(const std::string& section) const { return find(section) != nullptr; }

bool Ini::has(const std::string& section, const std::string& key) const {
  const Section* s = find(section);
  if (!s) return false;
  for (const auto& kv : s->entries)
    if (iequals(kv.first, key)) return true;
  return false;
}

std::string Ini::get(const std::string& section, const std::string& key, const std::string& def) const {
  const Section* s = find(section);
  if (!s) return def;
  for (const auto& kv : s->entries)
    if (iequals(kv.first, key)) return kv.second;
  return def;
}

void Ini::set(const std::string& rawSection, const std::string& rawKey, const std::string& rawValue) {
  const std::string section = singleLine(rawSection);
  const std::string key = singleLine(rawKey);
  const std::string value = singleLine(rawValue);
  Section* s = find(section);
  if (!s) {
    sections_.push_back({section, {}});
    s = &sections_.back();
  }
  for (auto& kv : s->entries)
    if (iequals(kv.first, key)) {
      kv.second = value;
      return;
    }
  s->entries.emplace_back(key, value);
}

void Ini::removeKey(const std::string& section, const std::string& key) {
  Section* s = find(section);
  if (!s) return;
  for (auto it = s->entries.begin(); it != s->entries.end(); ++it)
    if (iequals(it->first, key)) {
      s->entries.erase(it);
      return;
    }
}

void Ini::removeSection(const std::string& section) {
  for (auto it = sections_.begin(); it != sections_.end(); ++it)
    if (iequals(it->name, section)) {
      sections_.erase(it);
      return;
    }
}

}  // namespace bms
