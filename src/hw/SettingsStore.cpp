#include "SettingsStore.h"
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include "core/ConfigSource.h"

namespace bms {
namespace {

constexpr const char* kNvsNamespace = "bms";
constexpr const char* kNvsBlobKey = "cfg";   // blob: no ~4000 byte string limit
constexpr const char* kNvsLegacyKey = "ini";  // string written by the first firmware
constexpr const char* kNvsDirtyKey = "dirty";

std::string readNvs() {
  Preferences p;
  p.begin(kNvsNamespace, true);
  std::string out;
  const size_t n = p.getBytesLength(kNvsBlobKey);
  if (n > 0) {
    out.resize(n);
    if (p.getBytes(kNvsBlobKey, &out[0], n) != n) out.clear();
  } else {
    out = p.getString(kNvsLegacyKey, "").c_str();
  }
  p.end();
  return out;
}

bool readNvsDirty() {
  Preferences p;
  p.begin(kNvsNamespace, true);
  const bool d = p.getBool(kNvsDirtyKey, false);
  p.end();
  return d;
}

bool writeNvs(const std::string& text, bool dirty) {
  Preferences p;
  if (!p.begin(kNvsNamespace, false)) {
    Serial.println("nvs write FAILED");
    return false;
  }
  const size_t n = p.putBytes(kNvsBlobKey, text.data(), text.size());
  if (n == text.size()) p.putBool(kNvsDirtyKey, dirty);  // a failed blob write must not flag the old blob
  p.end();
  if (n != text.size()) {
    Serial.println("nvs write FAILED");
    return false;
  }
  return true;
}

}  // namespace

void SettingsStore::setDirty(bool dirty) {
  dirty_ = dirty;
  Preferences p;
  if (p.begin(kNvsNamespace, false)) {
    p.putBool(kNvsDirtyKey, dirty);
    p.end();
  }
}

void SettingsStore::begin() {
  dirty_ = readNvsDirty();
  ensureSd();
}

bool SettingsStore::ensureSd(bool forceRemount) {
  if (sd_ && !forceRemount && SD.cardType() != CARD_NONE) return true;
  SD.end();
  sd_ = SD.begin(GPIO_NUM_4, SPI, 25000000);
  if (sd_) {
    cardLoaded_ = false;  // a (re)mounted card may have been edited elsewhere: the next write keeps config.bak
    if (!SD.exists(kSdDir)) SD.mkdir(kSdDir);
    if (!SD.exists(kLogDir)) SD.mkdir(kLogDir);
    if (loaded_ && dirty_ && !skipReconcile_) reconcile();
  }
  return sd_;
}

bool SettingsStore::reconcile() {
  const std::string text = readNvs();
  if (text.empty()) return false;
  if (!writeCard(text, true)) return false;
  setDirty(false);
  Serial.println("config: card caught up with device settings (old file kept as config.bak)");
  return true;
}

bool SettingsStore::writeCard(const std::string& text, bool backupFirst) {
  // A card file that may differ from what this device last wrote is never replaced without a backup.
  if (backupFirst && SD.exists(kConfigPath) && !backupSd()) return false;
  const bool ok = writeSd(text);
  if (ok) cardLoaded_ = true;
  return ok;
}

bool SettingsStore::backupSd() {
  if (SD.exists(kConfigBakPath)) SD.remove(kConfigBakPath);
  return SD.rename(kConfigPath, kConfigBakPath);
}

Settings SettingsStore::load() {
  loaded_ = true;
  dirty_ = readNvsDirty();
  const std::string nvsText = readNvs();

  bool fileExists = false, readOk = false;
  std::string sdText;
  if (sd_) {
    fileExists = SD.exists(kConfigPath);
    if (fileExists) {
      File f = SD.open(kConfigPath, FILE_READ);
      if (f) {
        const size_t size = f.size();
        sdText = f.readString().c_str();
        f.close();
        readOk = sdText.size() == size;
      }
    }
  }

  const BootDecision d = decideBoot(sd_, fileExists, readOk, sdText, !nvsText.empty(), dirty_);
  Settings s;
  std::string text;
  switch (d.source) {
    case ConfigSource::Sd:
      text = sdText;
      ini_ = Ini::parse(text);
      s = Settings::fromIni(ini_);
      break;
    case ConfigSource::Nvs:
      text = nvsText;
      ini_ = Ini::parse(text);
      s = Settings::fromIni(ini_);
      break;
    case ConfigSource::Defaults:
      s = Settings::fromIni(Ini());
      s.toIni(ini_);
      text = ini_.serialize();
      writeNvs(text, false);  // defaults are not a pending device change
      dirty_ = false;
      break;
  }
  if (d.source == ConfigSource::Sd) cardLoaded_ = true;
  if (d.writeNvs) writeNvs(text, false);
  if (d.writeSd) {
    bool ok = true;
    if (d.backupSd && SD.exists(kConfigPath)) ok = backupSd();
    ok = ok && writeSd(text);
    if (ok) {
      cardLoaded_ = true;
      setDirty(false);
    }  // load() never sets dirty; only save() records a real device change
  }
  return s;
}

bool SettingsStore::save(const Settings& s) {
  s.toIni(ini_);
  const std::string text = ini_.serialize();
  const bool prior = dirty_;  // an earlier change never reached the card: its file must be backed up
  const bool nvsOk = writeNvs(text, true);  // device copy first, marked as not yet on the card
  dirty_ = true;
  skipReconcile_ = !nvsOk;  // stale NVS text must not be pushed to the card

  bool ok = false;
  if (!sd_ && ensureSd(true)) ok = !dirty_;  // remount reconciled with the text just stored
  if (!ok && sd_) {
    const bool backup = prior || !cardLoaded_;  // never overwrite a card file this session has not read
    ok = writeCard(text, backup);
    // A remount marks the card unseen, so the retry decides about the backup again.
    if (!ok && ensureSd(true)) ok = !dirty_ || writeCard(text, prior || !cardLoaded_);
  }
  skipReconcile_ = false;
  if (ok) {
    setDirty(false);
  } else if (!nvsOk) {
    Serial.println("settings NOT saved: NVS and SD writes failed");
  }
  return ok;
}

bool SettingsStore::writeSd(const std::string& text) {
  File f = SD.open(kConfigTmpPath, FILE_WRITE);
  if (!f) return false;
  const size_t n = f.write(reinterpret_cast<const uint8_t*>(text.data()), text.size());
  f.close();
  if (n != text.size()) return false;
  SD.remove(kConfigPath);
  return SD.rename(kConfigTmpPath, kConfigPath);
}

}  // namespace bms
