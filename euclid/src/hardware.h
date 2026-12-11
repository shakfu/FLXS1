// FLXS1 chips: gates, DACs, gate and CV inputs, front-panel buttons, MIDI out, EEPROM.
// Pin and port maps are copied from the main firmware (OutputController, InputModule, global.h).
#pragma once
#include <Arduino.h>
#include "core/engine.h"
#include "core/params.h"

namespace hw {

// Front-panel button indexes, as SW_* in lib/GlobalVariable/src/global.h.
enum Button : uint8_t {
  SW_STOP = 16, SW_PLAY = 17, SW_REC = 18,
  SW_CH0 = 19, SW_PGDN = 23, SW_PGUP = 24, SW_PATTERN = 25, SW_MENU = 26, SW_SHIFT = 27
};

// Sends engine events to the chips. Call only from the engine timer.
class ChipOutputs : public euclid::Outputs {
public:
  void gate(uint8_t track, bool on) override;
  void pitch(uint8_t track, uint8_t note) override;
  void accent(uint8_t track, bool on) override;
  void noteOn(uint8_t channel, uint8_t note, uint8_t velocity) override;
  void noteOff(uint8_t channel, uint8_t note) override;
  void clock(bool on) override;
  bool sentUsb = false;
};

void begin();
bool calibrated();

// Engine timer only. Reads the gate inputs and the encoder switch; returns gate inputs that rose, one bit each.
uint8_t pollInputs();
extern volatile bool encoderPressed;

// Main loop only.
void pollPanel();
bool fell(uint8_t button);
bool pressed(uint8_t button);
int32_t encoderDetents(); // since the last call
int16_t readCv(uint8_t input); // -1024 to 1024 for -5 V to +5 V, using the ADC calibration

bool loadSettings(euclid::Settings &s);
void saveSettings(const euclid::Settings &s);

} // namespace hw
