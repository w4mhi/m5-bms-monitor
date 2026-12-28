#include "hw/BmsScanner.h"
#include <NimBLEDevice.h>
#include <algorithm>
#include "core/EcoWorthyProtocol.h"
#include "core/Settings.h"

namespace bms {

std::vector<FoundDevice> scanForBatteries(uint32_t durationMs, bool ecoOnly) {
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(99);
  NimBLEScanResults results = scan->getResults(durationMs, false);
  const NimBLEUUID service(proto::kServiceUuid);
  std::vector<FoundDevice> out;
  for (int i = 0; i < results.getCount(); i++) {
    const NimBLEAdvertisedDevice* d = results.getDevice(i);
    FoundDevice f;
    f.name = d->getName();
    f.mac = normalizeMac(d->getAddress().toString());
    f.addr_type = d->getAddress().getType();
    f.rssi = d->getRSSI();
    f.eco = proto::looksLikeEcoWorthy(f.name, d->isAdvertisingService(service));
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
