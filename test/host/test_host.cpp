// Host regression tests for SysEx import and export. Run under ASan and UBSan.
//   test_host                 run the tests
//   test_host --seeds DIR     write the fuzz seed corpus to DIR
#include "firmware_env.h"

#include <stdio.h>
#include <set>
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

// Fills song and global settings with random values inside the ranges the UI allows.
static void random_globals(void)
{
  for (int i = 0; i < CHAIN_COUNT_MAX; i++)
  {
    for (int ch = 0; ch < SEQUENCECOUNT; ch++)
    {
      globalObj.chainChannelSelect[ch][i] = random(0, 2);
      globalObj.chainChannelMute[ch][i] = random(0, 2);
    }
    globalObj.chainPatternSelect[i] = random(0, CHAIN_COUNT_MAX);
    globalObj.chainPatternRepeatCount[i] = random(-64, 65);
    globalObj.chainModeMasterChannel[i] = random(0, SEQUENCECOUNT);
  }
  globalObj.dataInputStyle = random(0, 2);
  globalObj.pageButtonStyle = random(0, 2);
  for (int ch = 0; ch < SEQUENCECOUNT; ch++)
  {
    globalObj.outputNegOffset[ch] = random(0, 6);
    globalObj.midiChannel[ch] = random(1, 17);
  }
  globalObj.clockMode = random(0, 8);
  globalObj.tempoX100 = random(100, 100001);
}

static std::string song_fields(void)
{
  std::string out;
  char buf[64];
  for (int i = 0; i < CHAIN_COUNT_MAX; i++)
  {
    snprintf(buf, sizeof(buf), "[%d %d %d", globalObj.chainPatternSelect[i], globalObj.chainPatternRepeatCount[i],
             globalObj.chainModeMasterChannel[i]);
    out += buf;
    for (int ch = 0; ch < SEQUENCECOUNT; ch++)
    {
      snprintf(buf, sizeof(buf), " %d%d", globalObj.chainChannelSelect[ch][i], globalObj.chainChannelMute[ch][i]);
      out += buf;
    }
    out += "]";
  }
  return out;
}

static std::string global_fields(void)
{
  char buf[256];
  snprintf(buf, sizeof(buf), "%d %d %d %d %d %d %d %u %d %d %d %d", globalObj.dataInputStyle, globalObj.pageButtonStyle,
           globalObj.outputNegOffset[0], globalObj.outputNegOffset[1], globalObj.outputNegOffset[2],
           globalObj.outputNegOffset[3], globalObj.clockMode, (unsigned)globalObj.tempoX100, globalObj.midiChannel[0],
           globalObj.midiChannel[1], globalObj.midiChannel[2], globalObj.midiChannel[3]);
  return buf;
}

// Saved song data and global settings load back unchanged.
static void test_song_and_global_round_trip(void)
{
  env_reset();
  random_globals();
  std::string song = song_fields(), global = global_fields();
  saveFile.saveSongData();
  saveFile.saveGlobalData();

  globalObj.initSongData();
  globalObj.initGlobals();
  EXPECT(saveFile.readSongData() == FILE_EXISTS, "readSongData failed");
  EXPECT(saveFile.readGlobalData() == FILE_EXISTS, "readGlobalData failed");
  EXPECT(song_fields() == song, "song data differs:\n    want %s\n    got  %s", song.c_str(), song_fields().c_str());
  EXPECT(global_fields() == global, "global settings differ:\n    want %s\n    got  %s", global.c_str(),
         global_fields().c_str());
}

// A corrupt file loads defaults and is re-saved, so the next load parses (M3 path).
static void test_corrupt_files_reset(void)
{
  const char *names[] = {"songData", "globData"};
  for (const char *name : names)
  {
    env_reset();
    random_globals();
    const char junk[] = "{\"version\":18,\"songs\":[[0,[1,2";
    env_write_file(name, (const uint8_t *)junk, sizeof(junk));
    bool song = name[0] == 's';
    EXPECT((song ? saveFile.readSongData() : saveFile.readGlobalData()) == FILE_EXISTS, "%s: load failed", name);
    std::string want = song ? song_fields() : global_fields();
    if (song)
      globalObj.initSongData();
    else
      globalObj.initGlobals();
    std::string defaults = song ? song_fields() : global_fields();
    EXPECT(want == defaults, "%s: corrupt file did not load defaults", name);

    random_globals();
    EXPECT((song ? saveFile.readSongData() : saveFile.readGlobalData()) == FILE_EXISTS, "%s: reload failed", name);
    EXPECT((song ? song_fields() : global_fields()) == defaults, "%s: re-saved defaults did not reload", name);
  }
}

// Song and global values outside the UI ranges are clamped on load.
static void test_out_of_range_globals_clamped(void)
{
  env_reset();
  std::string song = "{\"version\":18,\"songs\":[[0";
  for (int i = 0; i < CHAIN_COUNT_MAX; i++)
    song += ",[1,1,1,1,200,5,9,0,0,0,0]";
  song += "]]}";
  env_write_file("songData", (const uint8_t *)song.c_str(), song.size() + 1);
  saveFile.readSongData();
  const char global[] = "{\"settings\":[18,0,0,2,2,2,2,0,0,1,2,3,4]}";
  env_write_file("globData", (const uint8_t *)global, sizeof(global));
  saveFile.readGlobalData();
  env_check_globals("after out-of-range load");
}

// A sector holding an unterminated JSON string and no NUL is parsed within its buffer.
static void test_unterminated_sectors(void)
{
  std::vector<uint8_t> sector(SECTORSIZE, 'a');
  memcpy(sector.data(), "{\"a\":\"", 6);
  const char *names[] = {"songData", "globData", "seqData"};
  for (const char *name : names)
  {
    env_reset();
    env_write_file(name, sector.data(), sector.size());
    if (name[1] == 'o')
      saveFile.readSongData();
    else if (name[1] == 'l')
      saveFile.readGlobalData();
    else
      saveFile.readSequenceData(0, 0); // slot 0 is offset 0 of seqData
  }
}

// The default chain (pattern 0 once, then repeat) loops back to chain index 0,
// on the internal clock and on a gate clock.
static void test_default_chain_loops(void)
{
  for (int gate = 0; gate < 2; gate++)
  {
    env_reset();
    if (gate)
    {
      env_set_clock_mode(EXTERNAL_CLOCK_GATE_0);
      env_gate_clock(0, 125000); // 120 BPM at 4 pulses per beat
    }
    env_start_chain();
    env_run_clock(5000000); // 120 BPM: a 16-step pattern lasts 2 s
    EXPECT(globalObj.chainModeActive && globalObj.playing, "gate %d: chain stopped", gate);
    EXPECT(globalObj.chainModeIndex == 0, "gate %d: chain index %d, expected 0", gate, globalObj.chainModeIndex);
    EXPECT(globalObj.queuePattern == 255, "gate %d: pattern %d still queued", gate, globalObj.queuePattern);
  }
}

// A pattern queued to change on the channel 4 reset loads when channel 4 ends.
static void test_pattern_change_on_channel_4(void)
{
  env_reset();
  globalObj.patternChangeTrigger = PATTERN_CHANGE_CHANNEL_3;
  saveFile.changePattern(1, 0b1111, globalObj.patternChangeTrigger);
  globalObj.playing = true;
  env_run_clock(3000000);
  EXPECT(globalObj.queuePattern == 255, "pattern %d still queued", globalObj.queuePattern);
  EXPECT(currentPattern == 1, "current pattern %d, expected 1", currentPattern);
}

// Steps visited by channel 0 while a gate clock of the given period plays for us microseconds.
static std::set<int> steps_played(uint8_t mode, int input, uint32_t period, uint32_t us)
{
  env_reset();
  env_set_clock_mode(mode);
  env_gate_clock(input, period);
  globalObj.playing = true;
  std::set<int> steps;
  for (uint32_t t = 0; t < us; t += 10000)
  {
    env_run_clock(10000);
    steps.insert(sequence[0].activeStep);
  }
  return steps;
}

// Each external gate clock mode plays a 16-step pattern from pulses on its own input only.
static void test_external_gate_clock(void)
{
  const uint32_t period = 125000; // 120 BPM at 4 pulses per beat
  for (int input = 0; input <= 4; input++)
  {
    uint8_t mode = EXTERNAL_CLOCK_GATE_0 + input; // the bidirectional port follows gate 3
    size_t n = steps_played(mode, input, period, 2500000).size();
    EXPECT(n == 16, "mode %d: %zu steps played, expected 16", mode, n);
    n = steps_played(mode, (input + 1) % 5, period, 2500000).size();
    EXPECT(n == 1, "mode %d, clock on another input: %zu steps played, expected 1", mode, n);
  }
}

// Channel 0's steps while a MIDI clock at 120 BPM (24 clocks per beat) plays on port for
// 2.5 s after a Start. With drop_every, the clock first runs clean for 3 s.
static std::set<int> midi_steps_played(uint8_t mode, int port, uint32_t drop_every = 0, uint32_t idle_us = 0)
{
  const uint32_t period = 20833;
  env_reset();
  env_run_clock(idle_us);
  env_set_clock_mode(mode);
  env_midi_send(port, 0xFA);
  env_midi_clock(port, period);
  if (drop_every)
  {
    env_run_clock(3000000);
    env_midi_clock(port, period, drop_every);
  }
  std::set<int> steps;
  for (int t = 0; t < 250; t++)
  {
    env_run_clock(10000);
    steps.insert(sequence[0].activeStep);
  }
  return steps;
}

// Each MIDI clock mode starts on Start and plays from clocks on its own port only, at the
// clock's tempo: 120 clocks are 20 steps of 6 clocks, so the 16-step pattern ends on step 4.
// The DIN handler's first average comes from the cycle counter, so several start times are tried.
static void test_midi_clock(void)
{
  for (uint32_t idle = 0; idle < 8; idle++)
  {
    midi_steps_played(EXTERNAL_MIDI_35_CLOCK, ENV_MIDI_DIN, 0, idle * 4000000);
    EXPECT(sequence[0].activeStep == 4, "DIN clock after %u s idle: on step %d, expected 4", idle * 4,
           sequence[0].activeStep);
  }
  const struct
  {
    uint8_t mode;
    int port;
  } cases[] = {{EXTERNAL_MIDI_35_CLOCK, ENV_MIDI_DIN}, {EXTERNAL_MIDI_USB_CLOCK, ENV_MIDI_USB}};
  for (auto c : cases)
  {
    size_t n = midi_steps_played(c.mode, c.port).size();
    EXPECT(n == 16, "mode %d: %zu steps played, expected 16", c.mode, n);
    EXPECT(sequence[0].activeStep == 4, "mode %d: on step %d, expected 4", c.mode, sequence[0].activeStep);
    EXPECT(globalObj.playing, "mode %d: not playing after Start", c.mode);
    n = midi_steps_played(c.mode, 1 - c.port).size();
    EXPECT(n == 1, "mode %d, clock on the other port: %zu steps played, expected 1", c.mode, n);
    EXPECT(!globalObj.playing, "mode %d: Start on the other port started playback", c.mode);
  }
}

// Stop pauses; a second Stop while paused returns every channel to its first step.
static void test_midi_stop(void)
{
  midi_steps_played(EXTERNAL_MIDI_USB_CLOCK, ENV_MIDI_USB);
  env_midi_send(ENV_MIDI_USB, 0xFC);
  env_run_clock(10000);
  EXPECT(!globalObj.playing, "still playing after Stop");
  EXPECT(sequence[0].activeStep != sequence[0].firstStep, "first Stop reset the position");
  env_midi_send(ENV_MIDI_USB, 0xFC);
  env_run_clock(10000);
  EXPECT(sequence[0].activeStep == sequence[0].firstStep, "step %d after second Stop", sequence[0].activeStep);
}

// Once its average has settled, the DIN clock handler re-sends a clock when one interval is
// about twice the average, so an occasional lost clock byte does not put the sequencer behind.
static void test_midi_din_missed_clock(void)
{
  midi_steps_played(EXTERNAL_MIDI_35_CLOCK, ENV_MIDI_DIN, 1000000); // no clock lost
  int expected = sequence[0].pulsesRemaining;
  midi_steps_played(EXTERNAL_MIDI_35_CLOCK, ENV_MIDI_DIN, 25);
  EXPECT(sequence[0].pulsesRemaining == expected, "%d pulses remaining with lost clocks, %d without",
         (int)sequence[0].pulsesRemaining, expected);
}

// A one-step drop from 120 to 60 BPM is followed on DIN as on USB, which has no lost-clock check.
// 3.1 s at 60 BPM is 75 clocks, 12.5 steps; a DIN clock locked at 120 BPM would be 12 steps further.
static void test_midi_tempo_halved(void)
{
  int step[2];
  for (int port = 0; port < 2; port++)
  {
    env_reset();
    env_set_clock_mode(port == ENV_MIDI_DIN ? EXTERNAL_MIDI_35_CLOCK : EXTERNAL_MIDI_USB_CLOCK);
    env_midi_send(port, 0xFA);
    env_midi_clock(port, 20833);
    env_run_clock(3000000);
    env_midi_clock(port, 41667);
    env_run_clock(3100000);
    step[port] = sequence[0].activeStep;
  }
  EXPECT(step[ENV_MIDI_DIN] == step[ENV_MIDI_USB], "DIN on step %d, USB on step %d", step[ENV_MIDI_DIN],
         step[ENV_MIDI_USB]);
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

static std::vector<uint8_t> load_seed(uint8_t selector, const std::string &json)
{
  std::vector<uint8_t> seed(1, selector);
  seed.insert(seed.end(), json.begin(), json.end());
  seed.push_back(0);
  return seed;
}

static void write_load_seeds(const std::string &dir)
{
  env_reset();
  random_globals();
  char buf[SECTORSIZE] = {0};
  saveFile.serializeSongData(buf);
  write_file(dir + "/song", load_seed(0, buf));
  memset(buf, 0, sizeof(buf));
  saveFile.serializeGlobalSettings(buf);
  write_file(dir + "/global", load_seed(1, buf));
  write_file(dir + "/global_v17", load_seed(1, "{\"settings\":[17,0,0,2,2,2,2,0,12000]}"));
  write_file(dir + "/global_no_midi", load_seed(1, "{\"settings\":[18,1,1,2,2,2,2,0,12000]}"));
}

static std::vector<uint8_t> song_seed(uint8_t clock)
{
  char buf[SECTORSIZE] = {0};
  saveFile.serializeSongData(buf);
  return load_seed(clock, buf);
}

// Byte 0 is the clock source, as fuzz_chain.cpp reads it.
static void write_chain_seeds(const std::string &dir)
{
  env_reset();
  for (int clock = 0; clock < 8; clock++)
    write_file(dir + "/default_clock" + std::to_string(clock), song_seed(clock));
  for (int i = 0; i < 4; i++)
  {
    random_globals();
    write_file(dir + "/random_" + std::to_string(i), song_seed(i));
  }
}

static void write_seeds(const std::string &dir)
{
  write_load_seeds(dir + "/load");
  write_chain_seeds(dir + "/chain");
  std::string sysex = dir + "/sysex";
  env_reset();
  random_pattern(0);
  write_file(sysex + "/full_pattern", framed(serialized(0, 0)));

  sequence[0].firstStep = 60;
  sequence[0].stepCount = 20;
  sequence[0].playMode = PLAY_PENDULUM;
  write_file(sysex + "/wrapped_range", framed(serialized(0, 0)));

  char empty[SECTORSIZE] = {0};
  saveFile.serializePattern(empty, 0, 0, true);
  write_file(sysex + "/empty_pattern", framed(empty));

  std::vector<uint8_t> four;
  for (int ch = 0; ch < SEQUENCECOUNT; ch++)
  {
    random_pattern(ch);
    std::vector<uint8_t> m = framed(serialized(ch, 0));
    four.insert(four.end(), m.begin(), m.end());
  }
  write_file(sysex + "/four_channels", four);

  // One pattern as exportSysexData() sends it: header, padded sector, footer.
  saveFile.saveSequenceData(0, 0, false);
  env_drain_cache();
  saveFile.exportSysexData();
  std::vector<uint8_t> exported;
  for (int i = 0; i < 3; i++)
    exported.insert(exported.end(), host_midi_out()[i].begin(), host_midi_out()[i].end());
  write_file(sysex + "/exported_pattern", exported);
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
      {"song_and_global_round_trip", test_song_and_global_round_trip},
      {"corrupt_files_reset", test_corrupt_files_reset},
      {"out_of_range_globals_clamped", test_out_of_range_globals_clamped},
      {"default_chain_loops", test_default_chain_loops},
      {"pattern_change_on_channel_4", test_pattern_change_on_channel_4},
      {"external_gate_clock", test_external_gate_clock},
      {"midi_clock", test_midi_clock},
      {"midi_stop", test_midi_stop},
      {"midi_din_missed_clock", test_midi_din_missed_clock},
      {"midi_tempo_halved", test_midi_tempo_halved},
      {"unterminated_sectors", test_unterminated_sectors},
  };
  for (auto &t : tests)
  {
    int before = failures;
    t.fn();
    printf("%s %s\n", failures == before ? "PASS" : "FAIL", t.name);
  }
  return failures ? 1 : 0;
}
