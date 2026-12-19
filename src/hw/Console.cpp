#include "Console.h"
#include <Arduino.h>
#include <map>
#include <sstream>

namespace bms::console {
namespace {

struct Command {
  std::string help;
  Handler handler;
};

std::map<std::string, Command>& commands() {
  static std::map<std::string, Command> c;
  return c;
}

std::string g_line;

void run(const std::string& line) {
  std::istringstream in(line);
  Args args;
  std::string word;
  while (in >> word) args.push_back(word);
  if (args.empty()) return;
  if (args[0] == "help") {
    for (const auto& kv : commands()) Serial.printf("  %s\n", kv.second.help.c_str());
    return;
  }
  auto it = commands().find(args[0]);
  if (it == commands().end()) {
    Serial.printf("unknown command '%s'; type help\n", args[0].c_str());
    return;
  }
  it->second.handler(args);
}

}  // namespace

void add(const std::string& name, const std::string& help, Handler handler) { commands()[name] = {help, handler}; }

void loop() {
  while (Serial.available()) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\r') continue;
    if (c == '\n') {
      const std::string line = g_line;
      g_line.clear();
      run(line);
    } else if (g_line.size() < 200) {
      g_line += c;
    }
  }
}

}  // namespace bms::console
