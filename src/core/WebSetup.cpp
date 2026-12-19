#include "WebSetup.h"
#include <cstdio>

namespace bms::websetup {

Mode chooseMode(bool wifiConnected) { return wifiConnected ? Mode::Home : Mode::Hotspot; }

std::string homeUrl(const std::string& ip, const std::string& code) { return "http://" + ip + "/?code=" + code; }

namespace {
std::string qrEscape(const std::string& s) {
  std::string out;
  for (char c : s) {
    if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"') out += '\\';
    out += c;
  }
  return out;
}
std::string trim(const std::string& s) {
  const size_t a = s.find_first_not_of(' ');
  if (a == std::string::npos) return "";
  const size_t b = s.find_last_not_of(' ');
  return s.substr(a, b - a + 1);
}
bool sameConstantTime(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  unsigned char diff = 0;
  for (size_t i = 0; i < a.size(); i++) diff |= static_cast<unsigned char>(a[i] ^ b[i]);
  return diff == 0;
}
}  // namespace

std::string wifiQr(const std::string& ssid, const std::string& password) {
  return "WIFI:T:WPA;S:" + qrEscape(ssid) + ";P:" + qrEscape(password) + ";;";
}

std::string groupCode(const std::string& code) {
  return code.size() == 8 ? code.substr(0, 4) + " " + code.substr(4) : code;
}

std::string countdown(uint32_t msLeft) {
  const uint32_t secs = msLeft / 1000 + (msLeft % 1000 ? 1 : 0);
  char buf[16];
  std::snprintf(buf, sizeof buf, "%u:%02u", static_cast<unsigned>(secs / 60), static_cast<unsigned>(secs % 60));
  return buf;
}

std::string sessionToken(uint32_t (*rnd)()) {
  std::string t;
  char buf[9];
  for (int i = 0; i < 4; i++) {
    std::snprintf(buf, sizeof buf, "%08x", static_cast<unsigned>(rnd()));
    t += buf;
  }
  return t;
}

void Gate::open(const std::string& code, const std::string& token) {
  open_ = true;
  code_ = code;
  token_ = token;
  wrong_ = 0;
}

void Gate::close() {
  open_ = false;
  code_.clear();
  token_.clear();
  wrong_ = 0;
}

Gate::Result Gate::tryCode(const std::string& typed) {
  if (!open_) return Result::Closed;
  std::string digits;
  for (char c : typed)
    if (c != ' ') digits += c;
  if (!code_.empty() && sameConstantTime(digits, code_)) return Result::Unlocked;
  wrong_++;
  return wrong_ >= kMaxWrongCodes ? Result::Exhausted : Result::Wrong;
}

bool Gate::hasSession(const std::string& cookieHeader) const {
  if (!open_ || token_.empty()) return false;
  const std::string prefix = std::string(kCookieName) + "=";
  size_t start = 0;
  while (start <= cookieHeader.size()) {
    size_t end = cookieHeader.find(';', start);
    if (end == std::string::npos) end = cookieHeader.size();
    const std::string pair = trim(cookieHeader.substr(start, end - start));
    if (pair.compare(0, prefix.size(), prefix) == 0 && sameConstantTime(pair.substr(prefix.size()), token_)) return true;
    start = end + 1;
  }
  return false;
}

std::string Gate::setCookieValue() const {
  return std::string(kCookieName) + "=" + token_ + "; Path=/; HttpOnly; SameSite=Strict";
}

}  // namespace bms::websetup
