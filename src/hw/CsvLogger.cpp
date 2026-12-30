#include "CsvLogger.h"
#include <SD.h>
#include "core/CsvFormat.h"
#include "hw/SettingsStore.h"

namespace bms {

bool appendCsv(const std::tm& local, bool clockValid, const std::string& rows) {
  const std::string path =
      std::string(kLogDir) + "/" + (clockValid ? csv::dailyFileName(local) : std::string("unsynced.csv"));
  bool isNew = !SD.exists(path.c_str());
  if (!isNew) {
    File probe = SD.open(path.c_str(), FILE_READ);
    isNew = probe && probe.size() == 0;  // an empty file still needs its header
    if (probe) probe.close();
  }
  File f = SD.open(path.c_str(), FILE_APPEND);
  if (!f) return false;
  const std::string data = isNew ? csv::header() + rows : rows;
  const size_t n = f.write(reinterpret_cast<const uint8_t*>(data.data()), data.size());
  if (n < data.size()) f.write('\n');  // a torn row must not swallow the next one
  f.close();
  return n == data.size();
}

void listLogs() {
  File dir = SD.open(kLogDir);
  if (!dir) {
    Serial.println("log: no logs folder");
    return;
  }
  while (File f = dir.openNextFile()) {
    if (!f.isDirectory()) Serial.printf("log: %s %u bytes\n", f.name(), static_cast<unsigned>(f.size()));
  }
  Serial.println("log: end of list");
}

void printLog(const std::string& name) {
  File f;
  if (name.find('/') == std::string::npos) f = SD.open((std::string(kLogDir) + "/" + name).c_str(), FILE_READ);
  if (!f || f.isDirectory()) {
    Serial.printf("log: no file %s\n", name.c_str());
    return;
  }
  Serial.printf("log: begin %s %u bytes\n", name.c_str(), static_cast<unsigned>(f.size()));
  uint8_t buf[512];
  for (int n; (n = f.read(buf, sizeof buf)) > 0;) Serial.write(buf, n);
  Serial.println("\nlog: end");
}

}  // namespace bms
