# Host tests

`make test` and `make fuzz` (from the repository root) build the SysEx pattern import, song and global settings loads, and chain playback for x86_64 under ASan, UBSan and LeakSanitizer. Needs clang with libFuzzer, and the Teensy core that `make` installs into `packages/`.

- `test_host.cpp`: deterministic tests. `test_host --seeds DIR` writes the fuzz seed corpus.
- `fuzz_chain.cpp`: libFuzzer target. Byte 0 picks the clock: internal, a gate clock on gate input 1-4 or the clock port, or DIN or USB MIDI clock after a Start. The rest becomes the first sector of `songData`; the song is loaded and its chain played for 2 s at 1000 BPM. Sequencer invariants are checked afterwards.
- `fuzz_load.cpp`: libFuzzer target. Byte 0 picks `songData` (even) or `globData` (odd); the rest becomes the file's first flash sector. Each input is loaded through `readSongData` or `readGlobalData`, and the loaded values are checked against the ranges `masterClock` needs.
- `fuzz_sysex.cpp`: libFuzzer target. The input is a stream of SysEx messages, each ending at its `0xF7`. Each input is imported, flushed through the flash cache and played for 64 clock pulses. Invariants on the sequencer state are checked after import and after playback.
- `firmware_env.cpp`: boots the firmware objects on a blank flash, as `setup()` does, and restores that state before each input.

What runs as on the device:
- `src/FlashMemory*.cpp`, `src/masterClock.cpp`, `src/midiModule.cpp`, `src/Sequencer.cpp`, `src/sequencer_*.cpp`, `lib/GlobalVariable`, ArduinoJson, `lib/SerialFlash/SerialFlashDirectory.cpp`, and the core's `WString` and `Print`.
- The SysEx and MIDI real-time handlers, which the Makefile extracts from `src/flxs1.ino` with awk. The clock wrapper's two function statics move to `firmware_env.cpp`, so `env_reset` can clear them.
- SysEx delivery in 290-byte chunks, as the Teensy core's `usb_midi.c` delivers it.

What differs:
- `host_stubs.cpp` replaces the hardware. Flash is a 16 MiB NOR array in RAM; out-of-range access aborts instead of wrapping. Output, ADC, SPI and EEPROM are stubs.
- The clock is simulated: each `millis()`/`micros()` read advances it 100 us, so the firmware's busy-waits end. `env_run_clock` turns that off and runs the four timer interrupts at their device intervals and priority order: DIN MIDI read, master clock, USB MIDI read with the sequencer. Handlers take no simulated time. `env_reset` restores the simulated time, so each input starts at the same cycle count.
- Inputs are low unless `env_gate_clock` drives a square wave on one gate input or the clock port. CV inputs and the latched gate inputs 5-8 stay low. `env_midi_clock` and `env_midi_send` queue MIDI real-time bytes, which the handlers receive at the next poll of their port. Song position, notes and control changes are not sent.
- Pointers and `long` are 8 bytes, not 4. Every ArduinoJson node is exactly twice its ARM size, so `host_json.h` doubles each `StaticJsonBuffer` to keep the device's capacity.
- `ubsan.supp` suppresses `float-cast-overflow` inside ArduinoJson only. The Teensy 3.2 has no FPU, and libgcc's soft-float conversion does not trap.
- A 32-bit build (`-m32`) would remove the size difference, but needs `gcc-multilib`.
