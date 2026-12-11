// Settings image for the Teensy EEPROM. The layout is versioned and checksummed.
#pragma once
#include "params.h"

namespace euclid {

// Magic (3), version (1), track values, global values, mute mask, checksum (2). Values are int16 little-endian.
constexpr size_t kImageSize = 4 + 2 * (kTracks * T_COUNT + G_COUNT) + 1 + 2;

void serialize(const Settings &s, uint8_t *image);
// False, and `s` untouched, if the magic, version or checksum is wrong. Values are clamped to their ranges.
bool deserialize(Settings &s, const uint8_t *image);

} // namespace euclid
