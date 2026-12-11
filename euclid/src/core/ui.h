// Front-panel editing model. The firmware maps buttons and the encoder to these calls.
#pragma once
#include "params.h"

namespace euclid {

enum Page : uint8_t { PAGE_TRACK, PAGE_GLOBAL };

class Ui {
public:
  explicit Ui(Settings &s) : s_(s) {}

  void selectTrack(uint8_t t);
  void toggleMute(uint8_t t);
  void togglePage();
  void nextParam(int8_t dir);
  // Encoder detents. `coarse` multiplies by 10 for tempo and by 4 otherwise.
  void turn(int16_t detents, bool coarse);
  // Step button n sets the parameter to its minimum plus n; `high` adds 16.
  void stepButton(uint8_t n, bool high);
  // Gives the selected track a new melody seed derived from `entropy`, switching it to shuffle
  // if its melody is fixed, up or down. Selects the seed so the display shows it.
  void reseed(uint32_t entropy);

  uint8_t track() const { return track_; }
  Page page() const { return page_; }
  uint8_t param() const { return param_[page_]; }
  const ParamInfo &info() const;
  int16_t value() const;

  // Incremented on every change, so the firmware can redraw and schedule a save.
  uint32_t revision() const { return revision_; }

private:
  int16_t &slot();
  void set(int32_t v);

  Settings &s_;
  uint8_t track_ = 0;
  Page page_ = PAGE_TRACK;
  uint8_t param_[2] = {T_HITS, G_TEMPO};
  uint32_t revision_ = 0;
};

} // namespace euclid
