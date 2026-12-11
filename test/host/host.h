// Harness hooks into the host stubs.
#pragma once
#include <stdint.h>
#include <vector>
void host_advance_us(uint64_t us);
// Saves the flash image; restore copies back only the range written since.
void host_flash_snapshot(void);
void host_flash_restore(void);
// SysEx messages sent through usbMIDI, one entry per sendSysEx() call.
std::vector<std::vector<uint8_t> > &host_midi_out(void);
