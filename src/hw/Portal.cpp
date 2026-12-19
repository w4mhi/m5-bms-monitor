// Portal.cpp
#include "Portal.h"
#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>
#include <algorithm>
#include <map>
#include "core/PortalPage.h"
#include "WifiManager.h"

namespace bms {
namespace {
constexpr uint32_t kPortalTimeoutMs = 10UL * 60UL * 1000UL;
constexpr unsigned kMaxCodeLength = 16;  // a longer entry is a wrong code, never copied into the gate

uint32_t rnd() { return static_cast<uint32_t>(esp_random()); }

std::string typedCode(const String& s) { return s.length() > kMaxCodeLength ? std::string() : std::string(s.c_str()); }

// WebServer::begin() returns nothing: its listening socket says whether it started.
class SetupServer final : public WebServer {
 public:
  using WebServer::WebServer;
  bool listening() { return static_cast<bool>(_server); }
};
}  // namespace

Portal::Portal() = default;
Portal::~Portal() { stop(); }

void Portal::startHotspot(Settings* settings, std::function<void()> onSave) {
  if (active_) return;
  settings_ = settings;
  onSave_ = std::move(onSave);
  WifiManager::initRadio();
  WiFi.mode(WIFI_AP_STA);
  scanSsids();
  secret_ = portal::hotspotPassword(rnd);
  if (!WiFi.softAP(websetup::kHotspotName, secret_.c_str())) {
    Serial.println("portal: AP start failed");
    secret_.clear();
    WiFi.mode(WIFI_STA);
    return;
  }
  dns_.reset(new DNSServer());
  dns_->start(53, "*", WiFi.softAPIP());
  // Bound to the soft AP address only: with the station on the home WiFi the ungated form must not answer there.
  web_.reset(new WebServer(WiFi.softAPIP(), 80));
  web_->on("/", HTTP_GET, [this] {
    if (hotspotRefused()) return;
    sendPage(200, portal::formPage(*settings_, ssids_));
  });
  web_->on("/save", HTTP_POST, [this] {
    if (hotspotRefused()) return;
    handleSave(portal::savedMessage(false));
  });
  web_->onNotFound([this] {
    if (hotspotRefused()) return;
    noStore();
    web_->sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/");
    web_->send(302, "text/plain", "");
  });
  web_->begin();
  opened(websetup::Mode::Hotspot);
  Serial.printf("portal: join WiFi '%s', open http://%s/\n", websetup::kHotspotName, WiFi.softAPIP().toString().c_str());
}

bool Portal::startHome(Settings* settings, std::function<void()> onSave) {
  if (active_ || WiFi.status() != WL_CONNECTED) return false;
  settings_ = settings;
  onSave_ = std::move(onSave);
  scanSsids();
  SetupServer* server = new SetupServer(80);
  web_.reset(server);
  const char* headers[] = {"Cookie"};
  web_->collectHeaders(headers, 1);
  web_->on("/", HTTP_GET, [this] {
    if (gate_.hasSession(web_->header("Cookie").c_str())) sendPage(200, portal::formPage(*settings_, ssids_));
    else if (web_->hasArg("code")) handleCode(typedCode(web_->arg("code")));
    else sendPage(200, portal::codePage(""));
  });
  web_->on("/unlock", HTTP_POST, [this] { handleCode(typedCode(web_->arg("code"))); });
  web_->on("/save", HTTP_POST, [this] {
    if (!gate_.hasSession(web_->header("Cookie").c_str())) {
      sendPage(403, portal::codePage("Enter the code shown on the monitor."));
      return;
    }
    handleSave(portal::savedMessage(true));
  });
  web_->onNotFound([this] {
    noStore();
    web_->send(404, "text/plain", "Not found");
  });
  server->begin();
  if (!server->listening()) {
    Serial.println("portal: web server start failed");
    web_.reset();
    return false;
  }
  secret_ = portal::hotspotPassword(rnd);
  gate_.open(secret_, websetup::sessionToken(rnd));
  opened(websetup::Mode::Home);
  Serial.printf("portal: open http://%s/ (code on screen)\n", WiFi.localIP().toString().c_str());
  return true;
}

void Portal::opened(websetup::Mode mode) {
  mode_ = mode;
  active_ = true;
  startedMs_ = millis();
  closeAtMs_ = 0;
}

void Portal::scanSsids() {
  const int n = WiFi.scanNetworks();
  ssids_.clear();
  for (int i = 0; i < n; i++) {
    const std::string s = WiFi.SSID(i).c_str();
    if (!s.empty() && std::find(ssids_.begin(), ssids_.end(), s) == ssids_.end()) ssids_.push_back(s);
  }
  WiFi.scanDelete();
}

// Second layer behind the bind: a hotspot request that did not arrive on the soft AP address gets a 404.
bool Portal::hotspotRefused() {
  if (web_->client().localIP() == WiFi.softAPIP()) return false;
  noStore();
  web_->send(404, "text/plain", "Not found");
  return true;
}

void Portal::noStore() { web_->sendHeader("Cache-Control", "no-store"); }

void Portal::sendPage(int code, const std::string& html) {
  noStore();
  web_->send(code, "text/html", html.c_str());
}

void Portal::handleSave(const char* savedMessage) {
  std::map<std::string, std::string> form;
  for (int i = 0; i < web_->args(); i++) form[web_->argName(i).c_str()] = web_->arg(i).c_str();
  const portal::ApplyResult result = portal::applyForm(*settings_, form);
  if (result == portal::ApplyResult::BrokerNeedsPassword && onSave_) onSave_();  // persist the cleared password
  if (result != portal::ApplyResult::Saved) {  // re-show the form with the reason and what was typed
    sendPage(200, portal::reshowPage(*settings_, ssids_, result, form));
    return;
  }
  if (onSave_) onSave_();
  sendPage(200, portal::savedPage(savedMessage));
  closeAtMs_ = millis() + 3000;
}

void Portal::handleCode(const std::string& typed) {
  using Result = websetup::Gate::Result;
  switch (gate_.tryCode(typed)) {
    case Result::Unlocked:
      noStore();
      web_->sendHeader("Set-Cookie", gate_.setCookieValue().c_str());
      web_->sendHeader("Location", "/");
      web_->send(302, "text/plain", "");
      return;
    case Result::Wrong: {
      const int left = gate_.triesLeft();
      sendPage(200, portal::codePage("Wrong code. " + std::to_string(left) + (left == 1 ? " try left." : " tries left.")));
      return;
    }
    case Result::Exhausted:  // tryCode does not latch: close the gate now, the page a second later
      gate_.close();
      sendPage(200, portal::savedPage("Too many wrong codes. The page is closed."));
      closeAtMs_ = millis() + 1000;
      return;
    case Result::Closed:
      noStore();
      web_->send(404, "text/plain", "Not found");
      return;
  }
}

void Portal::loop() {
  if (!active_) return;
  if (mode_ == websetup::Mode::Home && WiFi.status() != WL_CONNECTED) {
    stop();
    return;
  }
  if (dns_) dns_->processNextRequest();
  web_->handleClient();
  if (closeAtMs_ != 0 && static_cast<int32_t>(millis() - closeAtMs_) >= 0) stop();
  else if (millis() - startedMs_ > kPortalTimeoutMs) stop();
}

void Portal::stop() {
  if (!active_) return;
  web_->stop();
  web_.reset();
  if (dns_) {
    dns_->stop();
    dns_.reset();
  }
  if (mode_ == websetup::Mode::Hotspot) {  // home mode leaves the radio alone
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
  }
  active_ = false;
  secret_.clear();
  gate_.close();
  Serial.println("portal: closed");
}

std::string Portal::address() const {
  if (!active_) return "";
  return (mode_ == websetup::Mode::Home ? WiFi.localIP() : WiFi.softAPIP()).toString().c_str();
}

uint32_t Portal::msLeft() const {
  if (!active_) return 0;
  const uint32_t elapsed = millis() - startedMs_;
  return elapsed >= kPortalTimeoutMs ? 0 : kPortalTimeoutMs - elapsed;
}

bool Portal::hasClient() const {
  return active_ && mode_ == websetup::Mode::Hotspot && WiFi.softAPgetStationNum() > 0;
}

}  // namespace bms
