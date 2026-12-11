#include "params.h"
#include "scales.h"
#include <stdio.h>

namespace euclid {

const ParamInfo kTrackParams[T_COUNT] = {
    {"length", 1, kMaxLength, 16},
    {"hits", 0, kMaxLength, 4},
    {"rotate", 0, kMaxLength - 1, 0},
    {"accents", 0, kMaxLength, 0},
    {"divide", 1, 16, 1},
    {"gate %", 1, 99, 50},
    {"scale", 0, 12, 1}, // max is kScaleCount - 1; checked by the host test
    {"root", 0, 11, 0},
    {"octave", 0, 8, 3},
    {"melody", 0, MELODY_COUNT - 1, MELODY_SHUFFLE},
    {"seed", 0, 999, 1},
    {"range", 1, 24, 7},
    {"offset", 0, 24, 0},
    {"midi ch", 1, 16, 1},
};

const ParamInfo kGlobalParams[G_COUNT] = {
    {"tempo", 30, 300, 120},
    {"clock", 0, kClockSources - 1, 0},
    {"cv1 track", 0, kTracks, 0}, {"cv1 param", 0, T_COUNT - 1, T_HITS}, {"cv1 depth", -32, 32, 8},
    {"cv2 track", 0, kTracks, 0}, {"cv2 param", 0, T_COUNT - 1, T_ROTATION}, {"cv2 depth", -32, 32, 8},
    {"cv3 track", 0, kTracks, 0}, {"cv3 param", 0, T_COUNT - 1, T_OFFSET}, {"cv3 depth", -32, 32, 8},
    {"cv4 track", 0, kTracks, 0}, {"cv4 param", 0, T_COUNT - 1, T_ROOT}, {"cv4 depth", -32, 32, 8},
};

int16_t clampParam(const ParamInfo &p, int32_t v) {
  return (int16_t)(v < p.min ? p.min : v > p.max ? p.max : v);
}

void Settings::setDefaults() {
  static const int16_t hits[kTracks] = {4, 3, 5, 2};
  for (uint8_t t = 0; t < kTracks; t++) {
    for (uint8_t p = 0; p < T_COUNT; p++) track[t][p] = kTrackParams[p].def;
    track[t][T_HITS] = hits[t];
    track[t][T_MIDI_CHANNEL] = t + 1;
    track[t][T_SEED] = t + 1;
  }
  for (uint8_t g = 0; g < G_COUNT; g++) global[g] = kGlobalParams[g].def;
  muted = 0;
}

void Settings::clampAll() {
  for (uint8_t t = 0; t < kTracks; t++)
    for (uint8_t p = 0; p < T_COUNT; p++) track[t][p] = clampParam(kTrackParams[p], track[t][p]);
  for (uint8_t g = 0; g < G_COUNT; g++) global[g] = clampParam(kGlobalParams[g], global[g]);
  muted &= (1 << kTracks) - 1;
}

void formatValue(char *buf, size_t n, bool global, uint8_t param, int16_t v) {
  static const char *const kNotes[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  static const char *const kMelody[MELODY_COUNT] = {"fixed", "up", "down", "shuffle", "random", "sequence"};
  if (global) {
    if (param == G_CLOCK) {
      if (v == 0) snprintf(buf, n, "internal");
      else snprintf(buf, n, "gate %d", v);
      return;
    }
    if (param >= G_CV1_TRACK && (param - G_CV1_TRACK) % 3 == 0) {
      if (v == 0) snprintf(buf, n, "off");
      else snprintf(buf, n, "track %d", v);
      return;
    }
    if (param >= G_CV1_TRACK && (param - G_CV1_TRACK) % 3 == 1) {
      snprintf(buf, n, "%s", kTrackParams[v < T_COUNT ? v : 0].name);
      return;
    }
    snprintf(buf, n, "%d", v);
    return;
  }
  switch (param) {
  case T_SCALE: snprintf(buf, n, "%s", kScales[v < kScaleCount ? v : 0].name); return;
  case T_ROOT: snprintf(buf, n, "%s", kNotes[v % 12]); return;
  case T_MELODY: snprintf(buf, n, "%s", kMelody[v < MELODY_COUNT ? v : 0]); return;
  default: snprintf(buf, n, "%d", v); return;
  }
}

} // namespace euclid
