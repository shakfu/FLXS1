#include "engine.h"
#include "scales.h"

namespace euclid {

static bool due(uint32_t now, uint32_t at) { return (int32_t)(now - at) >= 0; }

bool InternalClock::poll(uint32_t now, int16_t bpm, uint32_t &period) {
  period = 15000000UL / (uint32_t)(bpm > 0 ? bpm : 1);
  if (!due(now, next_)) return false;
  next_ += period;
  if (due(now, next_)) next_ = now + period; // fell behind by a whole step: resynchronise
  return true;
}

int16_t Engine::effective(uint8_t t, uint8_t p) const {
  int32_t v = s_.track[t][p];
  for (uint8_t i = 0; i < kCvInputs; i++) {
    const int16_t *g = &s_.global[G_CV1_TRACK + 3 * i];
    if (g[0] == t + 1 && g[1] == p) v += (int32_t)cv[i] * g[2] / 1024;
  }
  v = clampParam(kTrackParams[p], v);
  switch (p) {
  case T_HITS: {
    int16_t len = effective(t, T_LENGTH);
    return v > len ? len : v;
  }
  case T_ROTATION: return v % effective(t, T_LENGTH);
  case T_ACCENTS: {
    int16_t hits = effective(t, T_HITS);
    return v > hits ? hits : v;
  }
  case T_SCALE: return v < kScaleCount ? v : kScaleCount - 1;
  default: return v;
  }
}

uint8_t shuffledDegree(uint16_t seed, uint8_t range, uint8_t index) {
  uint8_t order[24];
  if (range > sizeof order) range = sizeof order;
  for (uint8_t i = 0; i < range; i++) order[i] = i;
  uint32_t x = 0x9E3779B9u ^ (seed * 0x85EBCA6Bu); // nonzero for every seed
  for (uint8_t i = range - 1; i > 0; i--) { // Fisher-Yates
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    uint8_t j = x % (i + 1);
    uint8_t tmp = order[i];
    order[i] = order[j];
    order[j] = tmp;
  }
  return order[index % range];
}

uint8_t sequenceDegree(uint16_t seed, uint8_t range, uint8_t index) {
  uint32_t x = (uint32_t)seed << 8 | index; // lowbias32 integer hash
  x ^= x >> 16;
  x *= 0x7FEB352Du;
  x ^= x >> 15;
  x *= 0x846CA68Bu;
  x ^= x >> 16;
  return x % range;
}

uint32_t Engine::random() {
  rng_ ^= rng_ << 13;
  rng_ ^= rng_ >> 17;
  rng_ ^= rng_ << 5;
  return rng_;
}

void Engine::endNote(uint8_t t, Outputs &out) {
  Track &tr = tracks_[t];
  if (!tr.gateOn) return;
  out.gate(t, false);
  out.noteOff(tr.channel, tr.note);
  tr.gateOn = false;
}

void Engine::step(uint8_t t, uint32_t now, uint32_t period, Outputs &out) {
  Track &tr = tracks_[t];
  uint8_t len = effective(t, T_LENGTH);
  tr.pos = tr.pos == kIdle ? 0 : (tr.pos + 1) % len;

  uint8_t hits = effective(t, T_HITS), rot = effective(t, T_ROTATION);
  if (!isHit(tr.pos, len, hits, rot) || (s_.muted & (1 << t))) return;

  // Accents are spread evenly over the hits of one cycle, so every accent is on a hit.
  uint8_t hitIndex = 0;
  for (uint8_t i = 0; i < tr.pos; i++) hitIndex += isHit(i, len, hits, rot);
  bool accent = isHit(hitIndex, hits, effective(t, T_ACCENTS), 0);

  uint16_t range = effective(t, T_RANGE), degree = 0;
  switch (effective(t, T_MELODY)) {
  case MELODY_UP: degree = tr.hitCount % range; break;
  case MELODY_DOWN: degree = range - 1 - tr.hitCount % range; break;
  case MELODY_SHUFFLE: degree = shuffledDegree(effective(t, T_SEED), range, tr.hitCount % range); break;
  case MELODY_RANDOM: degree = random() % range; break;
  case MELODY_SEQUENCE: degree = sequenceDegree(effective(t, T_SEED), range, hitIndex); break;
  default: break;
  }
  tr.hitCount++;
  uint8_t note = degreeToNote(effective(t, T_SCALE), effective(t, T_ROOT), effective(t, T_OCTAVE),
                              degree + effective(t, T_OFFSET));

  endNote(t, out);
  out.pitch(t, note);
  out.accent(t, accent);
  out.gate(t, true);
  tr.note = note;
  tr.channel = effective(t, T_MIDI_CHANNEL);
  out.noteOn(tr.channel, note, accent ? 127 : 90);
  tr.gateOn = true;
  uint32_t length = (uint64_t)period * effective(t, T_DIVISION) * effective(t, T_GATE) / 100;
  tr.gateOffAt = now + (length < kMinGate ? kMinGate : length);
}

void Engine::tick(uint32_t now, uint32_t period, Outputs &out) {
  out.clock(true);
  clockOn_ = true;
  clockOffAt_ = now + (period / 2 < kClockPulse ? period / 2 : kClockPulse);
  for (uint8_t t = 0; t < kTracks; t++) {
    Track &tr = tracks_[t];
    if (tr.divCount == 0) step(t, now, period, out);
    tr.divCount = (tr.divCount + 1) % effective(t, T_DIVISION);
  }
}

void Engine::update(uint32_t now, Outputs &out) {
  for (uint8_t t = 0; t < kTracks; t++)
    if (tracks_[t].gateOn && due(now, tracks_[t].gateOffAt)) endNote(t, out);
  if (clockOn_ && due(now, clockOffAt_)) {
    out.clock(false);
    clockOn_ = false;
  }
}

void Engine::stop(Outputs &out, bool rewind) {
  for (uint8_t t = 0; t < kTracks; t++) {
    endNote(t, out);
    if (rewind) tracks_[t] = Track();
  }
  if (clockOn_) out.clock(false);
  clockOn_ = false;
}

} // namespace euclid
