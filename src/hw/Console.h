#pragma once
#include <functional>
#include <string>
#include <vector>

namespace bms::console {

using Args = std::vector<std::string>;  // Args[0] is the command name
using Handler = std::function<void(const Args&)>;

void add(const std::string& name, const std::string& help, Handler handler);
void loop();  // reads Serial and runs complete lines

}  // namespace bms::console
