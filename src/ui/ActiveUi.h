#pragma once
#include <sdkconfig.h>

// The screens this device shows: Ui draws for 320x240 (Core2), WideUi for 1280x720 (Tab5). Same public functions.
#if CONFIG_IDF_TARGET_ESP32P4
#include "ui/wide/WideUi.h"
namespace bms::ui {
using ActiveUi = wide::WideUi;
}
#else
#include "ui/Ui.h"
namespace bms::ui {
using ActiveUi = Ui;
}
#endif
