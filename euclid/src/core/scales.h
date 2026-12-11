#pragma once
#include <stdint.h>

namespace euclid {

struct Scale {
  const char *name;
  uint8_t count;
  uint8_t semitones[12];
};

extern const Scale kScales[];
extern const uint8_t kScaleCount;

// MIDI note of a scale degree. Degrees past the scale's length continue into higher octaves.
// octave 0-8 puts the root at MIDI 12 * (octave + 1). The result is clamped to 0-127.
uint8_t degreeToNote(uint8_t scale, uint8_t root, uint8_t octave, uint16_t degree);

// DAC code for a note at 1 V/octave, with MIDI 48 at 0 V.
// calNeg and calPos are the DAC codes for -10 V and +10 V from the calibration EEPROM.
uint16_t noteToDac(uint8_t note, uint16_t calNeg, uint16_t calPos);

// DAC code for a voltage in millivolts, -10000 to 10000.
uint16_t millivoltsToDac(int32_t mv, uint16_t calNeg, uint16_t calPos);

} // namespace euclid
