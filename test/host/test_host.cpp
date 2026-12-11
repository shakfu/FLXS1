// Host regression tests for SysEx import and export. Run under ASan and UBSan.
//   test_host                 run the tests
//   test_host --seeds DIR     write the fuzz seed corpus to DIR
#include "firmware_env.h"

#include <stdio.h>
#include <string>

static int failures = 0;
#define EXPECT(cond, ...)                          \
  do                                               \
  {                                                \
    if (!(cond))                                   \
    {                                              \
      fprintf(stderr, "  FAIL %s:%d: ", __FILE__, __LINE__); \
      fprintf(stderr, __VA_ARGS__);                \
      fprintf(stderr, "\n");                       \
      failures++;                                  \
    }                                              \
  } while (0)

// Fills a channel with random values inside the ranges the UI allows.
static void random_pattern(int ch)
{
  Sequencer &s = sequence[ch];
  s.stepCount = random(1, 65);
  s.firstStep = random(0, 64);
  s.playMode = random(0, 4);
  s.swingX100 = random(1, 100);
  s.clockDivision = random(1, 17);
  for (int i = 0; i < MAX_STEPS_PER_SEQUENCE; i++)
  {
    StepDatum &d = s.stepData[i];
    for (int p = 0; p < 4; p++)
      d.pitch[p] = random(0, 128);
    d.gateType = random(1, 9);
    d.gateLength = random(0, 256);
    d.arpType = random(0, 6);
    d.arpOctave = random(1, 6);
    d.arpSpdNum = random(1, 17);
    d.arpSpdDen = random(1, 65);
    d.velocity = random(-127, 128);
    d.glide = random(0, 128);
  }
}

static std::string serialized(int ch, int pattern)
{
  char buf[SECTORSIZE] = {0};
  saveFile.serializePattern(buf, ch, pattern, false);
  return std::string(buf);
}

static std::vector<uint8_t> framed(const std::string &json)
{
  std::vector<uint8_t> msg;
  msg.push_back(0xF0);
  msg.insert(msg.end(), json.begin(), json.end());
  msg.push_back(0xF7);
  return msg;
}

static void receive(const std::vector<uint8_t> &msg) { env_receive_sysex(msg.data(), msg.size()); }

// A pattern sent as one framed JSON message is stored and loads back unchanged.
static void test_import_one_message(void)
{
  env_reset();
  random_pattern(0);
  std::string want = serialized(0, 0);
  EXPECT(want.size() > 290, "pattern JSON should span several 290-byte chunks, got %zu bytes", want.size());

  env_reset();
  globalObj.sysex_status = SYSEX_READYFORDATA;
  receive(framed(want));
  EXPECT(env_drain_cache(), "cache did not flush");
  EXPECT(saveFile.readSequenceData(0, 0) == DESERIALIZE_FILE_LOADED, "slot 0/0 did not load");
  std::string got = serialized(0, 0);
  EXPECT(got == want, "slot 0/0 differs after import:\n    want %.300s\n    got  %.300s", want.c_str(), got.c_str());
}

// A message too large for the 4096-byte buffer is dropped; the next one still imports.
static void test_oversize_message_dropped(void)
{
  env_reset();
  random_pattern(1);
  std::string want = serialized(1, 0);

  env_reset();
  globalObj.sysex_status = SYSEX_READYFORDATA;
  std::vector<uint8_t> big(SECTORSIZE + 100, 'x');
  big.front() = 0xF0;
  big.back() = 0xF7;
  receive(big);
  receive(framed(want));
  EXPECT(env_drain_cache(), "cache did not flush");
  // The dropped message must not consume a slot: the pattern lands on channel 0.
  EXPECT(saveFile.readSequenceData(0, 0) == DESERIALIZE_FILE_LOADED, "slot 0/0 did not load");
  std::string got = serialized(0, 0);
  EXPECT(got.substr(got.find("\"data\"")) == want.substr(want.find("\"data\"")), "step data differs after import");
}

// What exportSysexData() sends, imported on a blank device, restores the same patterns.
static void test_export_import_round_trip(void)
{
  env_reset();
  std::string want[SEQUENCECOUNT];
  for (int ch = 0; ch < SEQUENCECOUNT; ch++)
  {
    random_pattern(ch);
    want[ch] = serialized(ch, 0);
    saveFile.saveSequenceData(ch, 0, false);
  }
  EXPECT(env_drain_cache(), "cache did not flush after save");
  EXPECT(saveFile.exportSysexData() == FILE_EXISTS, "export failed");
  std::vector<std::vector<uint8_t> > sent = host_midi_out();
  EXPECT(sent.size() == 3 * SEQUENCECOUNT * MAX_SAVED_PATTERNS, "export sent %zu messages", sent.size());

  env_reset();
  globalObj.sysex_status = SYSEX_READYFORDATA;
  for (size_t i = 0; i < sent.size() && i < 3 * SEQUENCECOUNT; i++)
    receive(sent[i]);
  EXPECT(env_drain_cache(), "cache did not flush after import");
  for (int ch = 0; ch < SEQUENCECOUNT; ch++)
  {
    int rc = saveFile.readSequenceData(ch, 0);
    EXPECT(rc == DESERIALIZE_FILE_LOADED, "channel %d pattern 0 did not load: %d", ch, rc);
    EXPECT(serialized(ch, 0) == want[ch], "channel %d pattern 0 differs after round trip", ch);
  }
}

// Imported data outside the UI ranges is clamped before playback uses it.
static void test_out_of_range_import_plays(void)
{
  env_reset();
  globalObj.sysex_status = SYSEX_READYFORDATA;
  std::string json = "{\"version\":20,\"status\":3662338634,"
                     "\"settings\":[200,4,0,0,9,250,4,99,-99,0,0,40,0,0,0,0,0,0,255,50,3,255,0,0,0,0],"
                     "\"data\":[[255,60,0,0,0,0,0,1,4,1,1,0,0,0,0,0,0],[3,60,0,0,0,0,0,1,4,1,1,0,0,0,0,0,0]]}";
  receive(framed(json));
  env_check_sequences("after out-of-range import");
  EXPECT(env_drain_cache(), "cache did not flush");
  env_play(64);
  env_check_sequences("after out-of-range playback");
}

static void write_file(const std::string &path, const std::vector<uint8_t> &bytes)
{
  FILE *f = fopen(path.c_str(), "wb");
  if (!f)
  {
    perror(path.c_str());
    exit(1);
  }
  fwrite(bytes.data(), 1, bytes.size(), f);
  fclose(f);
}

static void write_seeds(const std::string &dir)
{
  env_reset();
  random_pattern(0);
  write_file(dir + "/full_pattern", framed(serialized(0, 0)));

  sequence[0].firstStep = 60;
  sequence[0].stepCount = 20;
  sequence[0].playMode = PLAY_PENDULUM;
  write_file(dir + "/wrapped_range", framed(serialized(0, 0)));

  char empty[SECTORSIZE] = {0};
  saveFile.serializePattern(empty, 0, 0, true);
  write_file(dir + "/empty_pattern", framed(empty));

  std::vector<uint8_t> four;
  for (int ch = 0; ch < SEQUENCECOUNT; ch++)
  {
    random_pattern(ch);
    std::vector<uint8_t> m = framed(serialized(ch, 0));
    four.insert(four.end(), m.begin(), m.end());
  }
  write_file(dir + "/four_channels", four);

  // One pattern as exportSysexData() sends it: header, padded sector, footer.
  saveFile.saveSequenceData(0, 0, false);
  env_drain_cache();
  saveFile.exportSysexData();
  std::vector<uint8_t> exported;
  for (int i = 0; i < 3; i++)
    exported.insert(exported.end(), host_midi_out()[i].begin(), host_midi_out()[i].end());
  write_file(dir + "/exported_pattern", exported);
}

int main(int argc, char **argv)
{
  env_init();
  if (argc == 3 && std::string(argv[1]) == "--seeds")
  {
    write_seeds(argv[2]);
    return 0;
  }

  struct
  {
    const char *name;
    void (*fn)(void);
  } tests[] = {
      {"import_one_message", test_import_one_message},
      {"oversize_message_dropped", test_oversize_message_dropped},
      {"export_import_round_trip", test_export_import_round_trip},
      {"out_of_range_import_plays", test_out_of_range_import_plays},
  };
  for (auto &t : tests)
  {
    int before = failures;
    t.fn();
    printf("%s %s\n", failures == before ? "PASS" : "FAIL", t.name);
  }
  return failures ? 1 : 0;
}
