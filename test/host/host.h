// Harness hooks into the host stubs.
#pragma once
#include <stdint.h>
#include <vector>
void host_advance_us(uint64_t us);
// With auto-advance off, time moves only through host_advance_us() and delay().
void host_set_auto_advance(bool on);
// The simulated time, without advancing it.
uint64_t host_now_us(void);
// Sets the simulated time and the cycle counter that follows it.
void host_set_time_us(uint64_t us);
// Saves the flash image; restore copies back only the range written since.
void host_flash_snapshot(void);
void host_flash_restore(void);
// SysEx messages sent through usbMIDI, one entry per sendSysEx() call.
std::vector<std::vector<uint8_t> > &host_midi_out(void);
