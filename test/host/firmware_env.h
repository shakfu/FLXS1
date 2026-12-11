// Firmware objects and drivers shared by the host fuzz target and tests.
#pragma once
#include <Arduino.h>
#include <vector>

#include "FlashMemory.h"
#include "OutputController.h"
#include "Sequencer.h"
#include "globalVariable.h"
#include "host.h"
#include "masterClock.h"

extern GlobalVariable globalObj;
extern Sequencer sequence[SEQUENCECOUNT];
extern FlashMemory saveFile;
extern MasterClock clockMaster;

// Boots the firmware objects once on a blank flash, then snapshots them.
void env_init(void);
// Restores the snapshot taken by env_init(), simulated time included.
void env_reset(void);
// Delivers one received SysEx message the way the Teensy core does:
// 290-byte chunks, the last one flagged.
void env_receive_sysex(const uint8_t *msg, size_t len);
// Runs cacheWriteLoop() until the cache is flushed; false if it never finishes.
bool env_drain_cache(void);
// Plays all channels for the given number of clock pulses.
void env_play(int pulses);
// Runs the masterClock and sequencer timer interrupts for us microseconds of simulated time.
void env_run_clock(uint32_t us);
// Sets the clock mode and clock port direction as the clock menu does.
void env_set_clock_mode(uint8_t mode);
// Drives a square wave of the given period on gate input 0-3, or on the clock port (4).
// -1 leaves every input low.
void env_gate_clock(int input, uint32_t period_us);
// MIDI input ports: the 3.5 mm DIN-type jack (Serial3) and USB.
enum
{
  ENV_MIDI_DIN = 0,
  ENV_MIDI_USB = 1,
};
// Queues one MIDI real-time byte; the firmware reads it at that port's next poll.
void env_midi_send(int port, uint8_t byte);
// Sends a MIDI clock (0xF8) every period_us on port, from now on. With drop_every N > 0,
// every Nth clock is lost, as a missed byte on the DIN input would be.
void env_midi_clock(int port, uint32_t period_us, uint32_t drop_every = 0);
// Starts chain playback as the play button does.
void env_start_chain(void);
// Aborts if a channel holds a value the firmware indexes or divides with unchecked.
void env_check_sequences(const char *when);
// Replaces the first sector of a flash file with data, as a corrupt or foreign save would.
void env_write_file(const char *name, const uint8_t *data, size_t len);
// Aborts if song or global settings hold a value masterClock indexes or divides with unchecked.
void env_check_globals(const char *when);
