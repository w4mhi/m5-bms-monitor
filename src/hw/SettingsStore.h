#pragma once
#include "core/Ini.h"
#include "core/Settings.h"

namespace bms {

constexpr const char* kSdDir = "/bms-monitor";
constexpr const char* kLogDir = "/bms-monitor/logs";
constexpr const char* kConfigPath = "/bms-monitor/config.ini";
constexpr const char* kConfigTmpPath = "/bms-monitor/config.tmp";
constexpr const char* kConfigBakPath = "/bms-monitor/config.bak";

// config.ini on the SD card is the source of truth; NVS keeps a copy for when the card is missing.
class SettingsStore {
 public:
  void begin();                  // mounts the card
  Settings load();               // SD, else NVS, else defaults
  bool save(const Settings& s);  // writes NVS and SD; true when the SD copy was written
  bool ensureSd(bool forceRemount = false);  // mounts a card inserted after boot; remount after a failed write
  bool sdMounted() const { return sd_; }

 private:
  Ini ini_;
  bool sd_ = false;
  bool dirty_ = false;   // NVS holds a change the card has not received yet
  bool loaded_ = false;  // load() has run; before that the boot decision handles a dirty flag
  bool cardLoaded_ = false;  // this session's settings came from, or were written to, the card's config.ini
  bool skipReconcile_ = false;      // save() could not store the new text in NVS: NVS text is stale
  bool writeSd(const std::string& text);
  bool writeCard(const std::string& text, bool backupFirst);  // optional config.ini -> config.bak, then writeSd
  bool backupSd();                  // config.ini -> config.bak, replacing an older backup
  bool reconcile();                 // card came back with a pending change: back up, then write NVS text
  void setDirty(bool dirty);
};

}  // namespace bms
