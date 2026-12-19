// Portal.h
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "core/Settings.h"
#include "core/WebSetup.h"

class WebServer;
class DNSServer;

namespace bms {

// The setup web form, in one of two modes: on its own hotspot with a DNS catch-all, or on the home WiFi at the
// Core2's address behind a one-time code. Closes after a save, after 10 minutes, or on stop().
class Portal {
 public:
  Portal();
  ~Portal();
  void startHotspot(Settings* settings, std::function<void()> onSave);
  // The same form on the home WiFi at the Core2's address, behind a one-time code. False (nothing opened) when
  // WiFi is not connected or the server cannot start.
  bool startHome(Settings* settings, std::function<void()> onSave);
  void loop();
  void stop();
  bool active() const { return active_; }
  websetup::Mode mode() const { return active_ ? mode_ : websetup::Mode::Off; }
  const std::string& secret() const { return secret_; }  // hotspot password or home code; RAM only
  std::string address() const;  // home: WiFi.localIP(); hotspot: softAPIP(); "" when closed
  uint32_t msLeft() const;      // until the 10-minute timeout; 0 when closed
  bool hasClient() const;       // hotspot: a phone is joined

 private:
  void scanSsids();
  bool hotspotRefused();
  void noStore();
  void sendPage(int code, const std::string& html);
  void handleSave(const char* savedMessage);
  void handleCode(const std::string& typed);
  void opened(websetup::Mode mode);

  bool active_ = false;
  websetup::Mode mode_ = websetup::Mode::Off;
  std::string secret_;
  websetup::Gate gate_;
  uint32_t startedMs_ = 0;
  uint32_t closeAtMs_ = 0;
  Settings* settings_ = nullptr;
  std::function<void()> onSave_;
  std::vector<std::string> ssids_;
  std::unique_ptr<WebServer> web_;
  std::unique_ptr<DNSServer> dns_;
};

}  // namespace bms
