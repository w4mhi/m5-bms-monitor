#include "Screenshot.h"
#include <Arduino.h>
#include <string>

namespace bms {

void dumpScreenshot(M5Canvas& c) {
  Serial.printf("SHOT BEGIN %d %d\n", static_cast<int>(c.width()), static_cast<int>(c.height()));
  std::string line;
  char hex[5];
  for (int y = 0; y < c.height(); y++) {
    line.clear();
    for (int x = 0; x < c.width(); x++) {
      snprintf(hex, sizeof hex, "%04x", c.readPixel(x, y));
      line += hex;
    }
    Serial.println(line.c_str());
  }
  Serial.println("SHOT END");
}

}  // namespace bms
