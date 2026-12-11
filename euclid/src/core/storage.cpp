#include "storage.h"
#include <string.h>

namespace euclid {

static const uint8_t kMagic[4] = {'E', 'U', 'C', 2}; // last byte is the layout version

// Fletcher-16: unlike a plain byte sum, it also detects swapped bytes.
static uint16_t checksum(const uint8_t *data, size_t n) {
  uint16_t a = 0, b = 0;
  for (size_t i = 0; i < n; i++) {
    a = (a + data[i]) % 255;
    b = (b + a) % 255;
  }
  return (uint16_t)(b << 8 | a);
}

static uint8_t *put16(uint8_t *p, int16_t v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)((uint16_t)v >> 8);
  return p + 2;
}

static int16_t get16(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }

void serialize(const Settings &s, uint8_t *image) {
  uint8_t *p = image;
  memcpy(p, kMagic, 4);
  p += 4;
  for (uint8_t t = 0; t < kTracks; t++)
    for (uint8_t i = 0; i < T_COUNT; i++) p = put16(p, s.track[t][i]);
  for (uint8_t g = 0; g < G_COUNT; g++) p = put16(p, s.global[g]);
  *p++ = s.muted;
  uint16_t sum = checksum(image, p - image);
  p[0] = (uint8_t)sum;
  p[1] = (uint8_t)(sum >> 8);
}

bool deserialize(Settings &s, const uint8_t *image) {
  if (memcmp(image, kMagic, 4) != 0) return false;
  const size_t body = kImageSize - 2;
  if (checksum(image, body) != (uint16_t)(image[body] | image[body + 1] << 8)) return false;
  const uint8_t *p = image + 4;
  for (uint8_t t = 0; t < kTracks; t++)
    for (uint8_t i = 0; i < T_COUNT; i++, p += 2) s.track[t][i] = get16(p);
  for (uint8_t g = 0; g < G_COUNT; g++, p += 2) s.global[g] = get16(p);
  s.muted = *p;
  s.clampAll();
  return true;
}

} // namespace euclid
