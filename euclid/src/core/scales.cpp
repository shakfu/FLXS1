#include "scales.h"

namespace euclid {

const Scale kScales[] = {
    {"chromatic", 12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
    {"major", 7, {0, 2, 4, 5, 7, 9, 11}},
    {"minor", 7, {0, 2, 3, 5, 7, 8, 10}},
    {"dorian", 7, {0, 2, 3, 5, 7, 9, 10}},
    {"phrygian", 7, {0, 1, 3, 5, 7, 8, 10}},
    {"lydian", 7, {0, 2, 4, 6, 7, 9, 11}},
    {"mixolydian", 7, {0, 2, 4, 5, 7, 9, 10}},
    {"locrian", 7, {0, 1, 3, 5, 6, 8, 10}},
    {"harm minor", 7, {0, 2, 3, 5, 7, 8, 11}},
    {"pent major", 5, {0, 2, 4, 7, 9}},
    {"pent minor", 5, {0, 3, 5, 7, 10}},
    {"blues", 6, {0, 3, 5, 6, 7, 10}},
    {"whole tone", 6, {0, 2, 4, 6, 8, 10}},
};
const uint8_t kScaleCount = sizeof(kScales) / sizeof(kScales[0]);

uint8_t degreeToNote(uint8_t scale, uint8_t root, uint8_t octave, uint16_t degree) {
  const Scale &s = kScales[scale < kScaleCount ? scale : 0];
  int32_t note = 12 * (octave + 1) + root + s.semitones[degree % s.count] + 12 * (degree / s.count);
  return note > 127 ? 127 : (uint8_t)note;
}

uint16_t millivoltsToDac(int32_t mv, uint16_t calNeg, uint16_t calPos) {
  if (mv < -10000) mv = -10000;
  if (mv > 10000) mv = 10000;
  return (uint16_t)(calNeg + ((int32_t)calPos - calNeg) * (mv + 10000) / 20000);
}

uint16_t noteToDac(uint8_t note, uint16_t calNeg, uint16_t calPos) {
  // 1000 mV per 12 semitones. Working in 1/12 mV keeps it exact; 64-bit because span * 240000 passes 2^31.
  int64_t span = (int32_t)calPos - calNeg;
  int64_t twelfthsOfMv = ((int32_t)note - 48) * 1000 + 120000; // offset by +10 V
  return (uint16_t)(calNeg + (span * twelfthsOfMv + 120000) / 240000);
}

} // namespace euclid
