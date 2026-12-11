// Host tests for euclid/src/core under ASan and UBSan. Run by `make -C euclid test`.
#include "engine.h"
#include "scales.h"
#include "storage.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>

using namespace euclid;

static int failures = 0;
#define CHECK(cond)                                                                                \
  do {                                                                                             \
    if (!(cond)) {                                                                                 \
      printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                     \
      failures++;                                                                                  \
    }                                                                                              \
  } while (0)

// Bjorklund's algorithm, as in Toussaint, "The Euclidean algorithm generates traditional musical rhythms" (2005).
static std::string bjorklund(int n, int k) {
  if (k == 0) return std::string(n, '.');
  std::vector<std::string> a(k, "x"), b(n - k, ".");
  while (b.size() > 1) {
    size_t m = a.size() < b.size() ? a.size() : b.size();
    std::vector<std::string> na, nb;
    for (size_t i = 0; i < m; i++) na.push_back(a[i] + b[i]);
    for (size_t i = m; i < a.size(); i++) nb.push_back(a[i]);
    for (size_t i = m; i < b.size(); i++) nb.push_back(b[i]);
    a = na;
    b = nb;
  }
  std::string s;
  for (auto &x : a) s += x;
  for (auto &x : b) s += x;
  return s;
}

static std::string pattern(int n, int k, int r) {
  std::string s;
  for (int i = 0; i < n; i++) s += isHit(i, n, k, r) ? 'x' : '.';
  return s;
}

static bool isRotation(const std::string &a, const std::string &b) {
  return a.size() == b.size() && (a + a).find(b) != std::string::npos;
}

static void test_patterns() {
  CHECK(pattern(8, 3, 0) == "x..x..x.");
  CHECK(pattern(16, 4, 0) == "x...x...x...x...");
  CHECK(pattern(8, 3, 1) == "..x..x.x"); // rotation shifts left
  for (int n = 1; n <= kMaxLength; n++)
    for (int k = 0; k <= n; k++) {
      std::string p = pattern(n, k, 0);
      CHECK(isRotation(p, bjorklund(n, k)));
      for (int r = 0; r < n; r++) {
        std::string pr = pattern(n, k, r);
        int count = 0;
        for (char c : pr) count += c == 'x';
        CHECK(count == k);
        CHECK(isRotation(pr, p));
      }
    }
  CHECK(!isHit(0, 0, 1, 0));
  CHECK(isHit(5, 4, 9, 0)); // more hits than steps: every step
}

static void test_scales() {
  CHECK(kTrackParams[T_SCALE].max == kScaleCount - 1);
  for (uint8_t i = 0; i < kScaleCount; i++) {
    CHECK(kScales[i].count >= 5 && kScales[i].count <= 12);
    CHECK(kScales[i].semitones[0] == 0);
    for (uint8_t j = 1; j < kScales[i].count; j++) CHECK(kScales[i].semitones[j] > kScales[i].semitones[j - 1]);
  }
  CHECK(degreeToNote(1, 0, 3, 0) == 48);  // C3
  CHECK(degreeToNote(1, 0, 3, 2) == 52);  // E3
  CHECK(degreeToNote(1, 0, 3, 7) == 60);  // next octave
  CHECK(degreeToNote(1, 2, 3, 0) == 50);  // root D
  CHECK(degreeToNote(0, 11, 8, 200) == 127);

  const uint16_t neg = 1000, pos = 61000; // -10 V and +10 V
  CHECK(noteToDac(48, neg, pos) == 31000);       // 0 V
  CHECK(noteToDac(60, neg, pos) == 34000);       // +1 V: 3000 codes per volt
  CHECK(noteToDac(36, neg, pos) == 28000);       // -1 V
  CHECK(noteToDac(49, neg, pos) == 31250);       // one semitone
  CHECK(noteToDac(127, 0, 65535) > noteToDac(126, 0, 65535));
  CHECK(millivoltsToDac(5000, neg, pos) == 46000);
  CHECK(millivoltsToDac(-20000, neg, pos) == neg);
  CHECK(millivoltsToDac(20000, neg, pos) == pos);
}

struct Recorder : Outputs {
  std::vector<std::string> log;
  bool gates[kTracks] = {};
  int clockEdges = 0;
  void add(const char *fmt, int a, int b = 0, int c = 0) {
    char buf[64];
    snprintf(buf, sizeof buf, fmt, a, b, c);
    log.push_back(buf);
  }
  void gate(uint8_t t, bool on) override {
    gates[t] = on;
    add("gate %d %d", t, on);
  }
  void pitch(uint8_t t, uint8_t note) override { add("pitch %d %d", t, note); }
  void accent(uint8_t t, bool on) override { add("accent %d %d", t, on); }
  void noteOn(uint8_t ch, uint8_t note, uint8_t vel) override { add("on %d %d %d", ch, note, vel); }
  void noteOff(uint8_t ch, uint8_t note) override { add("off %d %d", ch, note); }
  void clock(bool on) override { clockEdges += on; }
  int count(const std::string &prefix) const {
    int n = 0;
    for (auto &l : log) n += l.compare(0, prefix.size(), prefix) == 0;
    return n;
  }
};

// Runs `steps` ticks of `period` microseconds with update() every 200 us, as the firmware does.
static void run(Engine &e, Recorder &r, int steps, uint32_t period, uint32_t &now) {
  for (int i = 0; i < steps; i++) {
    e.tick(now, period, r);
    for (uint32_t t = 0; t < period; t += 200) e.update(now + t, r);
    now += period;
  }
}

static std::string gatePattern(Engine &e, uint8_t track, int steps) {
  Recorder r;
  uint32_t now = 1000;
  std::string out;
  for (int i = 0; i < steps; i++) {
    size_t before = r.log.size();
    e.tick(now, 100000, r);
    bool on = false;
    char want[16];
    snprintf(want, sizeof want, "gate %d 1", track);
    for (size_t j = before; j < r.log.size(); j++) on |= r.log[j] == want;
    out += on ? 'x' : '.';
    for (uint32_t t = 0; t < 100000; t += 200) e.update(now + t, r);
    now += 100000;
  }

  return out;
}

static void test_engine_patterns() {
  Settings s;
  s.setDefaults();
  s.track[0][T_LENGTH] = 8;
  s.track[0][T_HITS] = 3;
  Engine e(s);
  CHECK(gatePattern(e, 0, 16) == "x..x..x.x..x..x.");

  // Divide 2: E(3,8) advances every second tick, so its hits land on ticks 0, 6 and 12.
  s.track[0][T_DIVISION] = 2;
  Engine e3(s);
  CHECK(gatePattern(e3, 0, 16) == "x.....x.....x...");

  s.track[0][T_DIVISION] = 1;
  s.muted = 1;
  Engine e4(s);
  CHECK(gatePattern(e4, 0, 8) == "........");
}

static void test_engine_notes() {
  Settings s;
  s.setDefaults();
  for (int t = 1; t < kTracks; t++) s.track[t][T_HITS] = 0;
  s.track[0][T_LENGTH] = 4;
  s.track[0][T_HITS] = 4;
  s.track[0][T_RANGE] = 3;
  s.track[0][T_MELODY] = MELODY_UP;
  s.track[0][T_GATE] = 50;
  Engine e(s);
  Recorder r;
  uint32_t now = 0;
  run(e, r, 4, 10000, now);
  // Major scale from C3, melody up over 3 degrees: C3 D3 E3 C3 = 48 50 52 48.
  std::vector<std::string> want = {"pitch 0 48", "accent 0 0", "gate 0 1", "on 1 48 90", "gate 0 0", "off 1 48",
                                   "pitch 0 50", "accent 0 0", "gate 0 1", "on 1 50 90", "gate 0 0", "off 1 50",
                                   "pitch 0 52", "accent 0 0", "gate 0 1", "on 1 52 90", "gate 0 0", "off 1 52",
                                   "pitch 0 48", "accent 0 0", "gate 0 1", "on 1 48 90", "gate 0 0", "off 1 48"};
  CHECK(r.log == want);
  CHECK(r.clockEdges == 4);

  // Gate length: 50% of a 10 ms step ends after 5 ms, at the first update at or past it.
  Recorder r2;
  Engine e2(s);
  e2.tick(0, 10000, r2);
  e2.update(4800, r2);
  CHECK(r2.gates[0]);
  e2.update(5000, r2);
  CHECK(!r2.gates[0]);

  // A note keeps its MIDI channel for the note off even if the setting changes while it plays.
  Recorder r3;
  Engine e3(s);
  e3.tick(0, 10000, r3);
  s.track[0][T_MIDI_CHANNEL] = 9;
  e3.stop(r3, true);
  CHECK(r3.log.back() == "off 1 48");
}

static void test_engine_accents() {
  Settings s;
  s.setDefaults();
  s.track[0][T_LENGTH] = 16;
  s.track[0][T_HITS] = 8;
  s.track[0][T_ACCENTS] = 2;
  Engine e(s);
  Recorder r;
  uint32_t now = 0;
  run(e, r, 16, 10000, now);
  int accented = 0, hits = 0;
  for (auto &l : r.log) {
    accented += l == "accent 0 1";
    hits += l == "accent 0 0" || l == "accent 0 1";
  }
  CHECK(hits == 8);
  CHECK(accented == 2);
  CHECK(r.count("on 1 ") == 8);
  // Accent count above hits is limited to the hits.
  s.track[0][T_ACCENTS] = 30;
  CHECK(e.effective(0, T_ACCENTS) == 8);
}

static void test_shuffle() {
  // Every seed and range gives a permutation, and the same one each time.
  int identity = 0;
  for (int seed = 0; seed <= 999; seed++)
    for (int range = 1; range <= 24; range++) {
      bool seen[24] = {};
      for (int i = 0; i < range; i++) {
        uint8_t d = shuffledDegree(seed, range, i);
        CHECK(d < range && !seen[d]);
        seen[d] = true;
        CHECK(shuffledDegree(seed, range, i) == d);
      }
      if (range == 7) {
        bool inOrder = true;
        for (int i = 0; i < 7; i++) inOrder &= shuffledDegree(seed, 7, i) == i;
        identity += inOrder;
      }
    }
  CHECK(identity <= 2); // 1000 seeds over 5040 orders of 7: about 0.2 expected in order

  // Seeds give different orders: of 1000 seeds, at least 800 distinct 7-note orders.
  std::vector<std::string> orders;
  for (int seed = 0; seed <= 999; seed++) {
    std::string o;
    for (int i = 0; i < 7; i++) o += (char)('0' + shuffledDegree(seed, 7, i));
    orders.push_back(o);
  }
  std::sort(orders.begin(), orders.end());
  CHECK(std::unique(orders.begin(), orders.end()) - orders.begin() >= 800);

  // The engine plays the order once per `range` hits, then repeats it.
  Settings s;
  s.setDefaults();
  for (int t = 1; t < kTracks; t++) s.track[t][T_HITS] = 0;
  s.track[0][T_LENGTH] = 4;
  s.track[0][T_HITS] = 4;
  s.track[0][T_RANGE] = 5;
  s.track[0][T_SCALE] = 0; // chromatic: note - 48 is the degree
  s.track[0][T_SEED] = 42;
  CHECK(s.track[0][T_MELODY] == MELODY_SHUFFLE);
  Engine e(s);
  Recorder r;
  uint32_t now = 0;
  run(e, r, 10, 10000, now);
  std::vector<int> notes;
  for (auto &l : r.log) {
    int t, n;
    if (sscanf(l.c_str(), "pitch %d %d", &t, &n) == 2) notes.push_back(n - 48);
  }
  CHECK(notes.size() == 10);
  for (int i = 0; i < 10; i++) CHECK(notes[i] == shuffledDegree(42, 5, i % 5));
}

static void test_sequence() {
  // Gaps: 7 notes from 7 degrees leave a degree out unless they form a permutation, which a shuffle always does.
  // Uniform draws give a permutation with probability 7!/7^7, 0.6%, so about 994 of 1000 seeds leave a gap.
  int gaps = 0;
  for (int seed = 0; seed <= 999; seed++) {
    bool seen[7] = {};
    for (int i = 0; i < 7; i++) {
      uint8_t d = sequenceDegree(seed, 7, i);
      CHECK(d < 7);
      CHECK(sequenceDegree(seed, 7, i) == d); // deterministic
      seen[d % 7] = true;
    }
    bool all = true;
    for (bool b : seen) all &= b;
    gaps += !all;
  }
  CHECK(gaps > 970);
  // Each degree comes up about equally often: 32000 draws over 7 degrees, each within 10% of 4571.
  int counts[7] = {};
  for (int seed = 0; seed <= 999; seed++)
    for (int i = 0; i < 32; i++) counts[sequenceDegree(seed, 7, i)]++;
  for (int c : counts) CHECK(c > 4114 && c < 5028);
  // Different seeds give different melodies.
  std::vector<std::string> melodies;
  for (int seed = 0; seed <= 999; seed++) {
    std::string m;
    for (int i = 0; i < 8; i++) m += (char)('0' + sequenceDegree(seed, 7, i));
    melodies.push_back(m);
  }
  std::sort(melodies.begin(), melodies.end());
  CHECK(std::unique(melodies.begin(), melodies.end()) - melodies.begin() >= 990);

  // The engine repeats the melody every pattern cycle, and adding hits keeps the earlier notes.
  Settings s;
  s.setDefaults();
  for (int t = 1; t < kTracks; t++) s.track[t][T_HITS] = 0;
  s.track[0][T_LENGTH] = 8;
  s.track[0][T_HITS] = 3;
  s.track[0][T_RANGE] = 12;
  s.track[0][T_SCALE] = 0; // chromatic: note - 48 is the degree
  s.track[0][T_SEED] = 7;
  s.track[0][T_MELODY] = MELODY_SEQUENCE;
  auto degrees = [&](int steps) {
    Engine e(s);
    Recorder r;
    uint32_t now = 0;
    run(e, r, steps, 10000, now);
    std::vector<int> out;
    for (auto &l : r.log) {
      int t, n;
      if (sscanf(l.c_str(), "pitch %d %d", &t, &n) == 2) out.push_back(n - 48);
    }
    return out;
  };
  std::vector<int> three = degrees(16);
  CHECK(three.size() == 6);
  for (int i = 0; i < 6; i++) CHECK(three[i] == sequenceDegree(7, 12, i % 3));
  s.track[0][T_HITS] = 5;
  std::vector<int> five = degrees(8);
  CHECK(five.size() == 5);
  for (int i = 0; i < 5; i++) CHECK(five[i] == sequenceDegree(7, 12, i));
}

static void test_modulation() {
  Settings s;
  s.setDefaults();
  s.track[0][T_LENGTH] = 16;
  s.track[0][T_HITS] = 4;
  s.global[G_CV1_TRACK] = 1;
  s.global[G_CV1_PARAM] = T_HITS;
  s.global[G_CV1_DEPTH] = 8;
  Engine e(s);
  e.cv[0] = 1024; // +5 V: +8 hits
  CHECK(e.effective(0, T_HITS) == 12);
  e.cv[0] = -1024;
  CHECK(e.effective(0, T_HITS) == 0);
  e.cv[0] = 512;
  CHECK(e.effective(0, T_HITS) == 8);
  CHECK(e.effective(1, T_HITS) == s.track[1][T_HITS]); // other tracks unaffected
  s.global[G_CV1_DEPTH] = 32;
  e.cv[0] = 1024;
  CHECK(e.effective(0, T_HITS) == 16); // limited to the length
  s.global[G_CV1_TRACK] = 0;
  CHECK(e.effective(0, T_HITS) == 4); // off

  // Two inputs on one parameter add.
  s.global[G_CV1_TRACK] = 1;
  s.global[G_CV1_PARAM] = T_ROTATION;
  s.global[G_CV1_DEPTH] = 4;
  s.global[G_CV2_TRACK] = 1;
  s.global[G_CV2_PARAM] = T_ROTATION;
  s.global[G_CV2_DEPTH] = 2;
  e.cv[0] = 1024;
  e.cv[1] = 1024;
  CHECK(e.effective(0, T_ROTATION) == 6);
}

static void test_shrinking_length() {
  // Shortening a pattern while it plays wraps the position instead of indexing past the new length.
  Settings s;
  s.setDefaults();
  s.track[0][T_LENGTH] = 32;
  Engine e(s);
  Recorder r;
  uint32_t now = 0;
  run(e, r, 30, 1000, now);
  CHECK(e.position(0) == 29);
  s.track[0][T_LENGTH] = 5;
  run(e, r, 1, 1000, now);
  CHECK(e.position(0) == 0);
}

static void test_clock() {
  InternalClock c;
  uint32_t period = 0;
  c.start(1000);
  int ticks = 0;
  uint32_t worstLate = 0;
  // Polling every 333 us, which does not divide the step: each tick must still come within one poll of
  // its ideal time. A clock that reschedules from `now` falls further behind on every step.
  for (uint32_t now = 1000; now < 1000 + 60000000; now += 333)
    if (c.poll(now, 120, period)) {
      uint32_t late = now - (1000 + ticks * 125000u);
      if (late > worstLate) worstLate = late;
      ticks++;
    }
  CHECK(period == 125000);
  CHECK(ticks == 480); // 60 s at 120 BPM, 4 steps per beat
  CHECK(worstLate < 333);
  // Survives the 32-bit microsecond counter wrapping.
  InternalClock w;
  w.start(0xFFFFFF00u);
  ticks = 0;
  for (uint32_t now = 0xFFFFFF00u, i = 0; i < 5000; i++, now += 200) ticks += w.poll(now, 300, period);
  CHECK(ticks == 20); // 1 s at 300 BPM
}

static void test_storage() {
  Settings a, b;
  a.setDefaults();
  a.track[2][T_HITS] = 7;
  a.global[G_CV3_DEPTH] = -5;
  a.muted = 0b1010;
  uint8_t img[kImageSize];
  serialize(a, img);
  b.setDefaults();
  CHECK(deserialize(b, img));
  CHECK(memcmp(&a.track, &b.track, sizeof a.track) == 0);
  CHECK(memcmp(&a.global, &b.global, sizeof a.global) == 0);
  CHECK(b.muted == 0b1010);

  uint8_t bad[kImageSize];
  memcpy(bad, img, kImageSize);
  bad[10] ^= 1;
  CHECK(!deserialize(b, bad));
  memset(bad, 0xFF, kImageSize); // erased EEPROM
  CHECK(!deserialize(b, bad));
  memcpy(bad, img, kImageSize);
  bad[3] = 1; // layout version 1 had no seed parameter
  CHECK(!deserialize(b, bad));

  // A valid image with out-of-range values loads clamped.
  a.track[0][T_LENGTH] = 200;
  a.global[G_TEMPO] = -3;
  serialize(a, img);
  CHECK(deserialize(b, img));
  CHECK(b.track[0][T_LENGTH] == kMaxLength);
  CHECK(b.global[G_TEMPO] == 30);
}

static void test_ui() {
  Settings s;
  s.setDefaults();
  Ui ui(s);
  CHECK(ui.param() == T_HITS);
  ui.turn(3, false);
  CHECK(s.track[0][T_HITS] == 7);
  ui.turn(100, false);
  CHECK(s.track[0][T_HITS] == kMaxLength);
  ui.selectTrack(2);
  ui.stepButton(4, false);
  CHECK(s.track[2][T_HITS] == 4);
  ui.nextParam(-1);
  CHECK(ui.param() == T_LENGTH);
  ui.stepButton(0, true);
  CHECK(s.track[2][T_LENGTH] == 17);
  ui.nextParam(-1);
  CHECK(ui.param() == T_MIDI_CHANNEL); // wraps
  ui.togglePage();
  CHECK(ui.page() == PAGE_GLOBAL && ui.param() == G_TEMPO);
  uint32_t rev = ui.revision();
  ui.turn(2, true);
  CHECK(s.global[G_TEMPO] == 140);
  CHECK(ui.revision() > rev);
  rev = ui.revision();
  s.global[G_TEMPO] = 300;
  ui.turn(1, false);
  CHECK(ui.revision() == rev); // clamped, no change
  ui.toggleMute(3);
  CHECK(s.muted == 0b1000);

  // Reseed: a new seed, shuffle unless the melody is random, and the seed shown.
  ui.selectTrack(1);
  s.track[1][T_MELODY] = MELODY_UP;
  for (uint32_t entropy = 0; entropy < 3000; entropy += 7) {
    int16_t old = s.track[1][T_SEED];
    rev = ui.revision();
    ui.reseed(entropy);
    CHECK(s.track[1][T_SEED] != old);
    CHECK(s.track[1][T_SEED] >= 0 && s.track[1][T_SEED] <= 999);
    CHECK(ui.revision() > rev);
  }
  CHECK(s.track[1][T_MELODY] == MELODY_SHUFFLE);
  CHECK(ui.page() == PAGE_TRACK && ui.param() == T_SEED);
  s.track[1][T_SEED] = 500;
  ui.reseed(500); // entropy that maps to the current seed
  CHECK(s.track[1][T_SEED] != 500);
  s.track[1][T_MELODY] = MELODY_RANDOM;
  ui.reseed(5);
  CHECK(s.track[1][T_MELODY] == MELODY_RANDOM);
  s.track[1][T_MELODY] = MELODY_SEQUENCE;
  ui.reseed(6);
  CHECK(s.track[1][T_MELODY] == MELODY_SEQUENCE);
}

static void test_format() {
  char buf[16];
  formatValue(buf, sizeof buf, false, T_ROOT, 3);
  CHECK(strcmp(buf, "D#") == 0);
  formatValue(buf, sizeof buf, false, T_SCALE, 9);
  CHECK(strcmp(buf, "pent major") == 0);
  formatValue(buf, sizeof buf, false, T_MELODY, MELODY_SHUFFLE);
  CHECK(strcmp(buf, "shuffle") == 0);
  formatValue(buf, sizeof buf, false, T_MELODY, MELODY_SEQUENCE);
  CHECK(strcmp(buf, "sequence") == 0);
  formatValue(buf, sizeof buf, true, G_CLOCK, 2);
  CHECK(strcmp(buf, "gate 2") == 0);
  formatValue(buf, sizeof buf, true, G_CV2_TRACK, 0);
  CHECK(strcmp(buf, "off") == 0);
  formatValue(buf, sizeof buf, true, G_CV2_PARAM, T_OFFSET);
  CHECK(strcmp(buf, "offset") == 0);
  formatValue(buf, sizeof buf, true, G_CV2_DEPTH, -4);
  CHECK(strcmp(buf, "-4") == 0);
}

int main() {
  struct {
    const char *name;
    void (*fn)();
  } tests[] = {
      {"patterns", test_patterns},       {"scales", test_scales},
      {"engine_patterns", test_engine_patterns}, {"engine_notes", test_engine_notes},
      {"engine_accents", test_engine_accents},   {"shuffle", test_shuffle},
      {"sequence", test_sequence},      {"modulation", test_modulation},
      {"shrinking_length", test_shrinking_length}, {"clock", test_clock},
      {"storage", test_storage},         {"ui", test_ui},
      {"format", test_format},
  };
  for (auto &t : tests) {
    int before = failures;
    t.fn();
    printf("%s %s\n", failures == before ? "PASS" : "FAIL", t.name);
  }
  return failures ? 1 : 0;
}
