// OLED (128x96) and the 23 front-panel LEDs. Main loop only.
#pragma once
#include "core/engine.h"
#include "core/ui.h"

namespace panel {

void begin();
void splash(const char *version, bool calibrated);
// Redraws what changed. `editing` shows the parameter being edited instead of the tracks.
void drawDisplay(const euclid::Engine &engine, const euclid::Settings &s, const euclid::Ui &ui, bool editing);
void drawLeds(const euclid::Engine &engine, const euclid::Settings &s, const euclid::Ui &ui, bool running);

} // namespace panel
