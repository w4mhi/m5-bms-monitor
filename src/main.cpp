#include <Arduino.h>
#include "App.h"

static bms::App app;

void setup() { app.setup(); }

void loop() { app.loop(); }
