// Settings of the Euclidean sequencer. Hardware-free; built on the host by euclid/test.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace euclid {

constexpr uint8_t kTracks = 4;
constexpr uint8_t kCvInputs = 4;
constexpr uint8_t kMaxLength = 32;

enum TrackParam : uint8_t {
  T_LENGTH, T_HITS, T_ROTATION, T_ACCENTS, T_DIVISION, T_GATE,
  T_SCALE, T_ROOT, T_OCTAVE, T_MELODY, T_SEED, T_RANGE, T_OFFSET, T_MIDI_CHANNEL,
  T_COUNT
};

// Each CV input has three entries: target track (0 = off), target track parameter, depth.
enum GlobalParam : uint8_t {
  G_TEMPO, G_CLOCK,
  G_CV1_TRACK, G_CV1_PARAM, G_CV1_DEPTH,
  G_CV2_TRACK, G_CV2_PARAM, G_CV2_DEPTH,
  G_CV3_TRACK, G_CV3_PARAM, G_CV3_DEPTH,
  G_CV4_TRACK, G_CV4_PARAM, G_CV4_DEPTH,
  G_COUNT
};

// SHUFFLE repeats an order of the degrees set by T_SEED. SEQUENCE gives each hit of a pattern cycle a degree
// set by T_SEED, with repeats. RANDOM picks a new degree on every hit. Stored by value: append new modes.
enum Melody : uint8_t {
  MELODY_FIXED, MELODY_UP, MELODY_DOWN, MELODY_SHUFFLE, MELODY_RANDOM, MELODY_SEQUENCE, MELODY_COUNT
};

// G_CLOCK: 0 = internal, 1-4 = gate input 1-4.
constexpr uint8_t kClockSources = 5;

struct ParamInfo {
  const char *name;
  int16_t min, max, def;
};

extern const ParamInfo kTrackParams[T_COUNT];
extern const ParamInfo kGlobalParams[G_COUNT];

struct Settings {
  int16_t track[kTracks][T_COUNT];
  int16_t global[G_COUNT];
  uint8_t muted; // bit t mutes track t

  void setDefaults();
  void clampAll();
};

int16_t clampParam(const ParamInfo &p, int32_t v);

// Writes the display text of a value, such as "D#" for a root or "gate 2" for a clock source.
void formatValue(char *buf, size_t n, bool global, uint8_t param, int16_t v);

} // namespace euclid
