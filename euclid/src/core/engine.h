// Euclidean pattern engine. Hardware-free: the firmware passes in time and receives events through Outputs.
#pragma once
#include "params.h"

namespace euclid {

// True if step `step` of a `length`-step pattern with `hits` evenly spaced hits is a hit.
// Gives the spacing of Bjorklund's algorithm up to rotation; rotation shifts the pattern left.
inline bool isHit(uint8_t step, uint8_t length, uint8_t hits, uint8_t rotation) {
  if (length == 0 || hits == 0) return false;
  if (hits >= length) return true;
  return (uint16_t)((step + rotation) % length) * hits % length < hits;
}

// Degree `index` of a shuffled order of 0 to range-1 (range at most 24). The order depends only on seed and range.
uint8_t shuffledDegree(uint16_t seed, uint8_t range, uint8_t index);

// Degree of hit `index` in the sequence melody: 0 to range-1, with repeats. Depends only on its arguments,
// so adding hits leaves the earlier notes unchanged.
uint8_t sequenceDegree(uint16_t seed, uint8_t range, uint8_t index);

class Outputs {
public:
  virtual void gate(uint8_t track, bool on) = 0;
  virtual void pitch(uint8_t track, uint8_t note) = 0;
  virtual void accent(uint8_t track, bool on) = 0;
  virtual void noteOn(uint8_t channel, uint8_t note, uint8_t velocity) = 0;
  virtual void noteOff(uint8_t channel, uint8_t note) = 0;
  virtual void clock(bool on) = 0;
};

// Step clock at 4 steps per beat. Schedules from the previous step, not from `now`, so it does not drift.
class InternalClock {
public:
  void start(uint32_t now) { next_ = now; }
  // True once per due step. `period` receives the step length in microseconds.
  bool poll(uint32_t now, int16_t bpm, uint32_t &period);

private:
  uint32_t next_ = 0;
};

class Engine {
public:
  explicit Engine(Settings &s) : s_(s) {}

  // CV inputs, -1024 to 1024 for -5 V to +5 V. Written by the firmware, read on each step.
  volatile int16_t cv[kCvInputs] = {0, 0, 0, 0};

  // Advance one step. `period` is the step length in microseconds, used for gate length.
  void tick(uint32_t now, uint32_t period, Outputs &out);
  // Ends gates and the clock pulse that are due. Call often; resolution is the call interval.
  void update(uint32_t now, Outputs &out);
  // Ends all notes. With `rewind`, the next tick plays step 0.
  void stop(Outputs &out, bool rewind);

  // Value of a track parameter after CV modulation, clamped to its range and to the other parameters.
  int16_t effective(uint8_t track, uint8_t param) const;

  // Current step of a track, or -1 before the first tick.
  int8_t position(uint8_t track) const { return tracks_[track].pos == kIdle ? -1 : tracks_[track].pos; }
  bool gateOn(uint8_t track) const { return tracks_[track].gateOn; }

private:
  static constexpr uint8_t kIdle = 0xFF;
  static constexpr uint32_t kClockPulse = 5000;
  static constexpr uint32_t kMinGate = 2000;

  struct Track {
    uint8_t pos = kIdle;
    uint8_t divCount = 0;
    uint16_t hitCount = 0;
    bool gateOn = false;
    uint8_t note = 0;
    uint8_t channel = 1;
    uint32_t gateOffAt = 0;
  };

  void endNote(uint8_t t, Outputs &out);
  void step(uint8_t t, uint32_t now, uint32_t period, Outputs &out);
  uint32_t random();

  Settings &s_;
  Track tracks_[kTracks];
  bool clockOn_ = false;
  uint32_t clockOffAt_ = 0;
  uint32_t rng_ = 0x9E3779B9;
};

} // namespace euclid
