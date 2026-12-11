#include "firmware_env.h"

#include <deque>
#include <stdio.h>

// Firmware objects, created as flxs1.ino and TimeController.cpp create them.
GlobalVariable globalObj;
Sequencer sequence[SEQUENCECOUNT];
FlashMemory saveFile;
static OutputController outputControl;
static ADC *adc = new ADC();
MasterClock clockMaster;
static midi::MidiInterface<HardwareSerial> serialMidi;
static MidiModule midiControl;

// TimeController forwards these calls through OutputController to saveFile.
struct HostTimeController
{
  void runDisplayLoop() {}
  int flashMemoryControl(int value) { return saveFile.flashMemoryControl(value); }
  void sysexMessageHandler(char *message) { saveFile.handleSysexData(message); }
};
static HostTimeController timeControl;

// Globals used by midiSysexHandlerWrapper, declared as in flxs1.ino.
static char *sysexBuffer = NULL;
static size_t sysexLength;
static bool sysexDiscard = false;
static bool sysexImportWriting = false;
static elapsedMicros sysexTimer;

// Function statics of midiClockPulseHandlerWrapper(), moved here by the Makefile.
static uint32_t last_clock_pulse_cyccnt;
static uint32_t avg_cyccnt;

// The MIDI handlers, extracted from src/flxs1.ino by the Makefile.
#include "midi_handlers.inc"

// MIDI bytes received but not yet read, per port, and the clock generator.
static std::deque<uint8_t> midiPending[2];
static int midiClockPort = -1;
static uint32_t midiClockPeriod, midiClockDrop, midiClockSent;
static uint64_t midiClockNext;

// Output hardware: playback calls these, the harness discards them.
void OutputController::noteOn(uint8_t, uint8_t, uint16_t, uint8_t, uint8_t, uint8_t, uint8_t, uint8_t, bool, bool,
                              uint8_t, uint16_t, uint8_t, bool, uint32_t, bool) {}
void OutputController::noteOff(uint8_t, uint8_t, bool) {}
void OutputController::allNotesOff(uint8_t) {}
void OutputController::clearVelocityOutput(uint8_t) {}
int16_t OutputController::cvInputCheck(uint8_t) { return 0; }
bool OutputController::gpioCheck(int8_t) { return false; }
void OutputController::sequenceArrayResetSequence(uint8_t channel) { sequence[channel].clockReset(true); }
// A square wave on one input, set by env_gate_clock(); the other inputs stay low.
static int gateClockInput = -1;
static uint32_t gateClockPeriod;
static bool gate_level(int input)
{
  return input == gateClockInput && host_now_us() % gateClockPeriod < gateClockPeriod / 2;
}
// Gate inputs 1-4 as the real inputRead() sets them; the latched inputs 5-8 stay low.
void OutputController::inputRead()
{
  for (int i = 0; i < 4; i++)
  {
    bool level = gate_level(i);
    ::globalObj.gateInputRose[i] = level && !::globalObj.gateInputRaw[i];
    ::globalObj.gateInputRaw[i] = level;
  }
}
void OutputController::dacTestLoop() {}
void OutputController::cv2update(uint8_t, uint32_t, uint32_t, uint32_t, bool) {}
bool OutputController::readClockPort()
{
  return ::globalObj.clockPortDirection() == CLOCK_PORT_INPUT && gate_level(4);
}
void OutputController::setClockOutput(bool value) { clockValue = value; }
void OutputController::flashMemoryStaggeredLoadLoop() { ::saveFile.staggeredLoadLoop(); }
void OutputController::flashMemoryLoadPattern(uint8_t pattern, uint8_t channelSelector)
{
  ::saveFile.loadPattern(pattern, channelSelector);
}
Zetaohm_AD5676::Zetaohm_AD5676() {}
Zetaohm_MCP4352::Zetaohm_MCP4352() {}

static GlobalVariable globalSnapshot;
static Sequencer sequenceSnapshot[SEQUENCECOUNT];
// Copy-constructed: a second FlashMemory() would allocate a SerialFlashPrint and leak it.
static FlashMemory *saveFileSnapshot;
static uint8_t currentPatternSnapshot;
static MasterClock clockMasterSnapshot;
static MidiModule midiControlSnapshot;
static uint64_t timeSnapshot;

void env_init(void)
{
  delay(500);
  globalObj.initialize(adc);
  for (int i = 0; i < SEQUENCECOUNT; i++)
    sequence[i].initialize(i, 16, 4, &outputControl, &globalObj);
  saveFile.initialize(&outputControl, sequence, &SerialFlash, adc, &globalObj);
  saveFile.initializeCache();
  env_set_clock_mode(globalObj.clockMode); // setup() in flxs1.ino, after the settings load
  currentPattern = 0;
  for (int i = 0; i < SEQUENCECOUNT; i++)
    sequence[i].initNewSequence(currentPattern, i);
  if (!env_drain_cache())
  {
    fprintf(stderr, "env_init: cache did not flush\n");
    abort();
  }
  // The SysEx handler ignores input for the first 6 s after boot.
  host_advance_us(6000000);
  midiControl.midiSetup(sequence, &globalObj);
  clockMaster.initialize(&outputControl, sequence, &serialMidi, &midiControl, &globalObj);
  // The pulse timer starts at 0 and catches up one pulse per tick, as at power-on.
  env_run_clock(1000000);

  globalSnapshot = globalObj;
  for (int i = 0; i < SEQUENCECOUNT; i++)
    sequenceSnapshot[i] = sequence[i];
  saveFileSnapshot = new FlashMemory(saveFile);
  currentPatternSnapshot = currentPattern;
  clockMasterSnapshot = clockMaster;
  midiControlSnapshot = midiControl;
  timeSnapshot = host_now_us();
  host_flash_snapshot();
}

void env_reset(void)
{
  globalObj = globalSnapshot;
  for (int i = 0; i < SEQUENCECOUNT; i++)
    sequence[i] = sequenceSnapshot[i];
  saveFile = *saveFileSnapshot;
  currentPattern = currentPatternSnapshot;
  clockMaster = clockMasterSnapshot;
  midiControl = midiControlSnapshot;
  host_set_time_us(timeSnapshot); // every input starts at the same cycle count
  midiPending[ENV_MIDI_DIN].clear();
  midiPending[ENV_MIDI_USB].clear();
  midiClockPort = -1;
  last_clock_pulse_cyccnt = 0;
  avg_cyccnt = 0;
  host_flash_restore();
  free(sysexBuffer);
  sysexBuffer = NULL;
  sysexDiscard = false;
  sysexImportWriting = false;
  host_midi_out().clear();
  gateClockInput = -1;
  randomSeed(1);
}

void env_receive_sysex(const uint8_t *msg, size_t len)
{
  const size_t chunk = 290; // USB_MIDI_SYSEX_MAX for Teensy 3.2
  while (len > chunk)
  {
    midiSysexHandlerWrapper(msg, chunk, false);
    msg += chunk;
    len -= chunk;
  }
  midiSysexHandlerWrapper(msg, len, true);
}

bool env_drain_cache(void)
{
  // cacheWriteLoop() holds off for 5 s after SysEx input, then takes one
  // step per CACHE_WRITE_DELAY (50 ms) for each of four stages per pattern.
  host_advance_us(5000001);
  for (int i = 0; i < 4 * CACHE_COUNT + 16; i++)
  {
    if (!saveFile.cacheWriteSwitch)
      return true;
    host_advance_us(CACHE_WRITE_DELAY + 1);
    saveFile.cacheWriteLoop();
  }
  return !saveFile.cacheWriteSwitch;
}

void env_play(int pulses)
{
  // 120 BPM internal clock: 4 pulses per beat, 125 ms apart, 4 sequencer runs per pulse.
  globalObj.playing = true;
  for (int i = 0; i < SEQUENCECOUNT; i++)
    sequence[i].clockStart();
  globalObj.wasPlaying = true;
  for (int p = 0; p < pulses; p++)
  {
    for (int i = 0; i < SEQUENCECOUNT; i++)
      sequence[i].ppqPulse(4);
    for (int t = 0; t < 4; t++)
    {
      for (int i = 0; i < SEQUENCECOUNT; i++)
        sequence[i].runSequence();
      host_advance_us(31250);
    }
  }
  globalObj.playing = false;
  globalObj.wasPlaying = false;
}

void env_midi_send(int port, uint8_t byte) { midiPending[port].push_back(byte); }

void env_midi_clock(int port, uint32_t period_us, uint32_t drop_every)
{
  midiClockPort = port;
  midiClockPeriod = period_us;
  midiClockDrop = drop_every;
  midiClockSent = 0;
  midiClockNext = host_now_us();
}

// The MIDI library's callbacks, as setup() in flxs1.ino registers them for serialMidi.
static void din_dispatch(uint8_t byte)
{
  switch (byte)
  {
  case 0xF8:
    midiClockPulseHandlerWrapper();
    break;
  case 0xFA:
  case 0xFB:
    midiStartContinueHandlerWrapper();
    break;
  case 0xFC:
    midiStopHandlerWrapper();
    break;
  }
}

static void midi_read(int port)
{
  while (!midiPending[port].empty())
  {
    uint8_t byte = midiPending[port].front();
    midiPending[port].pop_front();
    if (port == ENV_MIDI_DIN)
      din_dispatch(byte);
    else
      usbMidiRealTimeMessageHandler(byte);
  }
}

void env_run_clock(uint32_t us)
{
  // flxs1.ino's IntervalTimers, by priority: midiTimerLoop() (DIN MIDI read) every
  // kMidiClockInterval, masterLoop() every kMasterClockInterval, and sequencerLoop()
  // (USB MIDI read, then sequencerFunc()) every kSequenceTimerInterval microseconds.
  // Handlers take no simulated time, so each fires on its own interval.
  host_set_auto_advance(false);
  uint64_t end = host_now_us() + us;
  host_advance_us((kMasterClockInterval - host_now_us() % kMasterClockInterval) % kMasterClockInterval);
  while (host_now_us() < end)
  {
    uint64_t now = host_now_us();
    while (midiClockPort >= 0 && now >= midiClockNext)
    {
      midiClockSent++;
      if (midiClockDrop == 0 || midiClockSent % midiClockDrop != 0)
        env_midi_send(midiClockPort, 0xF8);
      midiClockNext += midiClockPeriod;
    }
    if (now % kMidiClockInterval == 0)
      midi_read(ENV_MIDI_DIN);
    clockMaster.masterClockFunc();
    if (now % kSequenceTimerInterval == 0)
    {
      midi_read(ENV_MIDI_USB);
      clockMaster.sequencerFunc();
    }
    host_advance_us(kMasterClockInterval);
  }
  host_set_auto_advance(true);
}

void env_set_clock_mode(uint8_t mode)
{
  // The STATE_EXTCLOCK handler in inputModule.cpp.
  globalObj.clockMode = mode;
  globalObj.setClockPortDirection(mode == EXTERNAL_CLOCK_BIDIRECTIONAL_INPUT ? CLOCK_PORT_INPUT : CLOCK_PORT_OUTPUT);
}

void env_gate_clock(int input, uint32_t period_us)
{
  gateClockInput = input;
  gateClockPeriod = period_us;
}

void env_start_chain(void)
{
  // The SW_PLAY handler in inputModule.cpp, with chain mode off.
  saveFile.changePattern(globalObj.chainPatternSelect[globalObj.chainModeIndex], globalObj.patternChannelSelector, 0);
  globalObj.chainModeActive = 1;
  globalObj.fastChainModePatternCount = 0;
  globalObj.queuePattern = 255;
  globalObj.chainModeCount[globalObj.chainModeIndex] = 0;
  globalObj.playing = true;
}

static void check(bool ok, const char *when, int channel, const char *field, long value)
{
  if (ok)
    return;
  fprintf(stderr, "%s: index %d %s out of range: %ld\n", when, channel, field, value);
  abort();
}

void env_check_sequences(const char *when)
{
  for (int ch = 0; ch < SEQUENCECOUNT; ch++)
  {
    Sequencer &s = sequence[ch];
    check(s.channel == ch, when, ch, "channel", s.channel);
    check(s.pattern < CACHE_COUNT / 4, when, ch, "pattern", s.pattern);
    check(s.stepCount >= 1 && s.stepCount <= MAX_STEPS_PER_SEQUENCE, when, ch, "stepCount", s.stepCount);
    check(s.firstStep < MAX_STEPS_PER_SEQUENCE, when, ch, "firstStep", s.firstStep);
    check(s.activeStep < MAX_STEPS_PER_SEQUENCE, when, ch, "activeStep", s.activeStep);
    for (int i = 0; i < MAX_STEPS_PER_SEQUENCE; i++)
    {
      check(s.stepData[i].arpSpdNum >= 1, when, ch, "arpSpdNum", s.stepData[i].arpSpdNum);
      check(s.stepData[i].arpSpdDen >= 1, when, ch, "arpSpdDen", s.stepData[i].arpSpdDen);
    }
  }
}

void env_write_file(const char *name, const uint8_t *data, size_t len)
{
  SerialFlashFile f = SerialFlash.open(name);
  if (!f)
  {
    fprintf(stderr, "env_write_file: %s does not exist\n", name);
    abort();
  }
  f.seek(0);
  f.erase4k();
  f.seek(0);
  f.write(data, len < SECTORSIZE ? len : SECTORSIZE);
  f.close();
}

void env_check_globals(const char *when)
{
  for (int i = 0; i < CHAIN_COUNT_MAX; i++)
  {
    // masterClock.cpp indexes sequenceArray[] and the chain arrays with these.
    check(globalObj.chainModeMasterChannel[i] < SEQUENCECOUNT, when, i, "chainModeMasterChannel", globalObj.chainModeMasterChannel[i]);
    check(globalObj.chainPatternSelect[i] < CHAIN_COUNT_MAX, when, i, "chainPatternSelect", globalObj.chainPatternSelect[i]);
  }
  // masterClock::changeTempo() divides by tempoX100 / 100.
  check(globalObj.tempoX100 >= 100 && globalObj.tempoX100 <= 100000, when, -1, "tempoX100", (long)globalObj.tempoX100);
}
