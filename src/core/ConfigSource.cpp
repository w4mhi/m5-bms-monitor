#include "ConfigSource.h"
#include <sstream>
#include "Ini.h"

namespace bms {

bool configTextUsable(const std::string& text) {
  // Ini has no section enumeration; a section shows up as a header line in the serialized form.
  std::istringstream in(Ini::parse(text).serialize());
  std::string line;
  while (std::getline(in, line))
    if (!line.empty() && line[0] == '[') return true;
  return false;
}

BootDecision decideBoot(bool sdMounted, bool sdFileExists, bool sdReadOk, const std::string& sdText,
                        bool nvsHasText, bool dirty) {
  const ConfigSource fallback = nvsHasText ? ConfigSource::Nvs : ConfigSource::Defaults;
  if (!sdMounted) return {fallback, false, false, false};
  if (dirty && nvsHasText) return {ConfigSource::Nvs, true, sdFileExists, false};
  if (sdFileExists && sdReadOk && configTextUsable(sdText)) return {ConfigSource::Sd, false, false, true};
  if (sdFileExists) return {fallback, true, true, false};
  return {fallback, true, false, false};
}

}  // namespace bms
