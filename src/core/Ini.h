#pragma once
#include <string>
#include <utility>
#include <vector>

namespace bms {

// Minimal INI document. Keeps section and key order; drops comments.
class Ini {
 public:
  static Ini parse(const std::string& text);
  std::string serialize() const;

  bool has(const std::string& section, const std::string& key) const;
  std::string get(const std::string& section, const std::string& key, const std::string& def = "") const;
  void set(const std::string& section, const std::string& key, const std::string& value);
  void removeKey(const std::string& section, const std::string& key);
  void removeSection(const std::string& section);
  bool hasSection(const std::string& section) const;

 private:
  struct Section {
    std::string name;
    std::vector<std::pair<std::string, std::string>> entries;
  };
  std::vector<Section> sections_;
  Section* find(const std::string& name);
  const Section* find(const std::string& name) const;
};

}  // namespace bms
