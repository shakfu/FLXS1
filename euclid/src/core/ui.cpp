#include "ui.h"

namespace euclid {

const ParamInfo &Ui::info() const {
  return page_ == PAGE_TRACK ? kTrackParams[param_[0]] : kGlobalParams[param_[1]];
}

int16_t &Ui::slot() { return page_ == PAGE_TRACK ? s_.track[track_][param_[0]] : s_.global[param_[1]]; }

int16_t Ui::value() const { return page_ == PAGE_TRACK ? s_.track[track_][param_[0]] : s_.global[param_[1]]; }

void Ui::set(int32_t v) {
  int16_t clamped = clampParam(info(), v);
  if (clamped == slot()) return;
  slot() = clamped;
  revision_++;
}

void Ui::selectTrack(uint8_t t) {
  if (t >= kTracks) return;
  track_ = t;
  page_ = PAGE_TRACK;
  revision_++;
}

void Ui::toggleMute(uint8_t t) {
  if (t >= kTracks) return;
  s_.muted ^= 1 << t;
  revision_++;
}

void Ui::togglePage() {
  page_ = page_ == PAGE_TRACK ? PAGE_GLOBAL : PAGE_TRACK;
  revision_++;
}

void Ui::nextParam(int8_t dir) {
  uint8_t count = page_ == PAGE_TRACK ? (uint8_t)T_COUNT : (uint8_t)G_COUNT;
  param_[page_] = (param_[page_] + count + dir) % count;
  revision_++;
}

void Ui::turn(int16_t detents, bool coarse) {
  int32_t scale = coarse ? (page_ == PAGE_GLOBAL && param_[1] == G_TEMPO ? 10 : 4) : 1;
  set(value() + (int32_t)detents * scale);
}

void Ui::reseed(uint32_t entropy) {
  int16_t *t = s_.track[track_];
  int16_t seed = (int16_t)(entropy % 999);
  t[T_SEED] = seed >= t[T_SEED] ? seed + 1 : seed; // never the current seed
  if (t[T_MELODY] == MELODY_FIXED || t[T_MELODY] == MELODY_UP || t[T_MELODY] == MELODY_DOWN) t[T_MELODY] = MELODY_SHUFFLE;
  page_ = PAGE_TRACK;
  param_[PAGE_TRACK] = T_SEED;
  revision_++;
}

void Ui::stepButton(uint8_t n, bool high) { set(info().min + n + (high ? 16 : 0)); }

} // namespace euclid
