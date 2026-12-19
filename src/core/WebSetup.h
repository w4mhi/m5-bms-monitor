#pragma once
#include <cstdint>
#include <string>

namespace bms::websetup {

enum class Mode { Off, Hotspot, Home };

constexpr int kMaxWrongCodes = 5;
constexpr const char* kCookieName = "bms_session";
constexpr const char* kHotspotName = "BMS-Monitor-Setup";
constexpr const char* kHotspotAddress = "192.168.4.1";

// The Network button: the page on the home WiFi when connected, else the hotspot.
Mode chooseMode(bool wifiConnected);
// "http://<ip>/?code=<code>"
std::string homeUrl(const std::string& ip, const std::string& code);
// "WIFI:T:WPA;S:<ssid>;P:<password>;;" with \ ; , : " escaped by a backslash.
std::string wifiQr(const std::string& ssid, const std::string& password);
// "48271903" -> "4827 1903"; any other length is returned unchanged.
std::string groupCode(const std::string& code);
// "m:ss", rounded up to the next whole second: 600000 -> "10:00", 1 -> "0:01", 0 -> "0:00".
std::string countdown(uint32_t msLeft);
// 32 lower-case hex characters from four rnd() calls ("%08x" each).
std::string sessionToken(uint32_t (*rnd)());

// The home page's lock: one code and one session token per opening.
class Gate {
 public:
  enum class Result { Unlocked, Wrong, Exhausted, Closed };
  void open(const std::string& code, const std::string& token);  // resets the wrong-code count
  void close();                                                   // forgets code and token
  bool isOpen() const { return open_; }
  // Spaces in `typed` are ignored. Closed when not open. The kMaxWrongCodes-th wrong code returns Exhausted.
  Result tryCode(const std::string& typed);
  int wrongCodes() const { return wrong_; }
  int triesLeft() const { return kMaxWrongCodes - wrong_; }
  // True when the Cookie header has kCookieName=<token> among its "; "-separated pairs (constant-time compare);
  // false when closed or the token is empty.
  bool hasSession(const std::string& cookieHeader) const;
  // "bms_session=<token>; Path=/; HttpOnly; SameSite=Strict"
  std::string setCookieValue() const;

 private:
  bool open_ = false;
  std::string code_;
  std::string token_;
  int wrong_ = 0;
};

}  // namespace bms::websetup
