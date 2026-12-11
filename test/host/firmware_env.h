// Firmware objects and drivers shared by the host fuzz target and tests.
#pragma once
#include <Arduino.h>
#include <vector>

#include "FlashMemory.h"
#include "OutputController.h"
#include "Sequencer.h"
#include "globalVariable.h"
#include "host.h"

extern GlobalVariable globalObj;
extern Sequencer sequence[SEQUENCECOUNT];
extern FlashMemory saveFile;

// Boots the firmware objects once on a blank flash, then snapshots them.
void env_init(void);
// Restores the snapshot taken by env_init().
void env_reset(void);
// Delivers one received SysEx message the way the Teensy core does:
// 290-byte chunks, the last one flagged.
void env_receive_sysex(const uint8_t *msg, size_t len);
// Runs cacheWriteLoop() until the cache is flushed; false if it never finishes.
bool env_drain_cache(void);
// Plays all channels for the given number of clock pulses.
void env_play(int pulses);
// Aborts if a channel holds a value the firmware indexes or divides with unchecked.
void env_check_sequences(const char *when);
