# Host tests

`make test` and `make fuzz` (from the repository root) build the SysEx pattern import path for x86_64 under ASan, UBSan and LeakSanitizer. Needs clang with libFuzzer, and the Teensy core that `make` installs into `packages/`.

- `test_host.cpp`: deterministic tests. `test_host --seeds DIR` writes the fuzz seed corpus.
- `fuzz_sysex.cpp`: libFuzzer target. The input is a stream of SysEx messages, each ending at its `0xF7`. Each input is imported, flushed through the flash cache and played for 64 clock pulses. Invariants on the sequencer state are checked after import and after playback.
- `firmware_env.cpp`: boots the firmware objects on a blank flash, as `setup()` does, and restores that state before each input.

What runs as on the device:
- `src/FlashMemory*.cpp`, `src/Sequencer.cpp`, `src/sequencer_*.cpp`, `lib/GlobalVariable`, ArduinoJson, `lib/SerialFlash/SerialFlashDirectory.cpp`, and the core's `WString` and `Print`.
- `midiSysexHandlerWrapper`, which the Makefile extracts from `src/flxs1.ino` with awk.
- SysEx delivery in 290-byte chunks, as the Teensy core's `usb_midi.c` delivers it.

What differs:
- `host_stubs.cpp` replaces the hardware. Flash is a 16 MiB NOR array in RAM; out-of-range access aborts instead of wrapping. Output, ADC, SPI and EEPROM are stubs.
- The clock is simulated: each `millis()`/`micros()` read advances it 100 us, so the firmware's busy-waits end.
- Pointers and `long` are 8 bytes, not 4. Every ArduinoJson node is exactly twice its ARM size, so `host_json.h` doubles each `StaticJsonBuffer` to keep the device's capacity.
- `ubsan.supp` suppresses `float-cast-overflow` inside ArduinoJson only. The Teensy 3.2 has no FPU, and libgcc's soft-float conversion does not trap.
- A 32-bit build (`-m32`) would remove the size difference, but needs `gcc-multilib`.
