#include "firmware_env.h"

#include <stdio.h>

// Firmware objects, created as flxs1.ino and TimeController.cpp create them.
GlobalVariable globalObj;
Sequencer sequence[SEQUENCECOUNT];
FlashMemory saveFile;
static OutputController outputControl;
static ADC *adc = new ADC();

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

// midiSysexHandlerWrapper(), extracted from src/flxs1.ino by the Makefile.
#include "sysex_handler.inc"

// Output hardware: playback calls these, the harness discards them.
void OutputController::noteOn(uint8_t, uint8_t, uint16_t, uint8_t, uint8_t, uint8_t, uint8_t, uint8_t, bool, bool,
                              uint8_t, uint16_t, uint8_t, bool, uint32_t, bool) {}
void OutputController::noteOff(uint8_t, uint8_t, bool) {}
void OutputController::allNotesOff(uint8_t) {}
void OutputController::clearVelocityOutput(uint8_t) {}
int16_t OutputController::cvInputCheck(uint8_t) { return 0; }
bool OutputController::gpioCheck(int8_t) { return false; }
void OutputController::sequenceArrayResetSequence(uint8_t channel) { sequence[channel].clockReset(true); }
Zetaohm_AD5676::Zetaohm_AD5676() {}
Zetaohm_MCP4352::Zetaohm_MCP4352() {}

static GlobalVariable globalSnapshot;
static Sequencer sequenceSnapshot[SEQUENCECOUNT];
// Copy-constructed: a second FlashMemory() would allocate a SerialFlashPrint and leak it.
static FlashMemory *saveFileSnapshot;
static uint8_t currentPatternSnapshot;

void env_init(void)
{
  delay(500);
  globalObj.initialize(adc);
  for (int i = 0; i < SEQUENCECOUNT; i++)
    sequence[i].initialize(i, 16, 4, &outputControl, &globalObj);
  saveFile.initialize(&outputControl, sequence, &SerialFlash, adc, &globalObj);
  saveFile.initializeCache();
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

  globalSnapshot = globalObj;
  for (int i = 0; i < SEQUENCECOUNT; i++)
    sequenceSnapshot[i] = sequence[i];
  saveFileSnapshot = new FlashMemory(saveFile);
  currentPatternSnapshot = currentPattern;
  host_flash_snapshot();
}

void env_reset(void)
{
  globalObj = globalSnapshot;
  for (int i = 0; i < SEQUENCECOUNT; i++)
    sequence[i] = sequenceSnapshot[i];
  saveFile = *saveFileSnapshot;
  currentPattern = currentPatternSnapshot;
  host_flash_restore();
  free(sysexBuffer);
  sysexBuffer = NULL;
  sysexDiscard = false;
  sysexImportWriting = false;
  host_midi_out().clear();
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

static void check(bool ok, const char *when, int channel, const char *field, long value)
{
  if (ok)
    return;
  fprintf(stderr, "%s: channel %d %s out of range: %ld\n", when, channel, field, value);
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
