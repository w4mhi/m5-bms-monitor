#include "hw/BmsScanner.h"
#include <BLEDevice.h>
#include <algorithm>
#include "core/EcoWorthyProtocol.h"
#include "core/Settings.h"

namespace bms {

std::vector<FoundDevice> scanForBatteries(uint32_t durationMs, bool ecoOnly) {
  BLEScan* scan = BLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(99);
  std::vector<FoundDevice> out;
  BLEScanResults* results = scan->start((durationMs + 999) / 1000, false);  // whole seconds
  if (!results) return out;
  const BLEUUID service(proto::kServiceUuid);
  for (int i = 0; i < results->getCount(); i++) {
    BLEAdvertisedDevice d = results->getDevice(i);
    FoundDevice f;
    f.name = d.getName().c_str();
    f.mac = normalizeMac(d.getAddress().toString().c_str());
    f.addr_type = d.getAddressType();
    f.rssi = d.getRSSI();
    f.eco = proto::looksLikeEcoWorthy(f.name, d.isAdvertisingService(service));
    if (!ecoOnly || f.eco) out.push_back(f);
  }
  scan->clearResults();
  std::sort(out.begin(), out.end(), [](const FoundDevice& a, const FoundDevice& b) {
    if (a.eco != b.eco) return a.eco;
    return a.rssi > b.rssi;
  });
  return out;
}

}  // namespace bms
