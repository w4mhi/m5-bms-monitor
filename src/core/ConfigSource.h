#pragma once
#include <string>

namespace bms {

enum class ConfigSource { Sd, Nvs, Defaults };

struct BootDecision {
  ConfigSource source;
  bool writeSd;   // write the chosen text to config.ini (temp + rename)
  bool backupSd;  // first rename the existing config.ini to config.bak
  bool writeNvs;  // mirror the chosen text to NVS
};

// sdText is the file contents when sdReadOk. "Usable" means it parses with at least one section.
BootDecision decideBoot(bool sdMounted, bool sdFileExists, bool sdReadOk, const std::string& sdText,
                        bool nvsHasText, bool dirty);

bool configTextUsable(const std::string& text);

}  // namespace bms
