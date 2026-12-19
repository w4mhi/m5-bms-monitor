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

}  // namespace bms
