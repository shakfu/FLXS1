# Changelog

Build, tooling and correctness changes. Firmware features are in `docs/releaseNotes.md`.

## Unreleased

### Added

- `euclid/`: a 4-track Euclidean sequencer firmware for the same hardware, with scale-quantized pitch CV with seeded random melodies, accent CV, MIDI notes out, CV input modulation and settings saved to the Teensy EEPROM. It shares the toolchain, `lib/` and the Zetaohm chip drivers with the main firmware. `make euclid` builds it, and `make test` runs its core tests on the host. Not yet run on hardware. See `euclid/README.md`.

## 20b8 (2026-12-11)

Tested on one FLXS1 with front-panel checks only. Passed: N2, N5, N7, N8, N9, N10, N11, N12 and N13. Not tested on hardware: M1, N6, N14, N15, N16, and the USB MIDI and gate clocks. Results are in `docs/dev/device-test.md`.

### Added

- `make test` builds the SysEx import path, the song and global settings loads and chain playback for the host under ASan and UBSan and runs `test/host`: import, oversize drop, export-import round trip, playback of out-of-range data, song and global round trips, corrupt and unterminated files, the default chain loop on the internal and a gate clock, a pattern change on channel 4, each external gate clock mode, and DIN and USB MIDI clock with Start, Stop, a lost DIN clock and a tempo halving. `make fuzz FUZZ_TIME=<s>` fuzzes all three paths with libFuzzer. The harness compiles the real `FlashMemory`, `Sequencer`, `masterClock`, `midiModule`, ArduinoJson and SerialFlash sources and extracts the MIDI handlers from `flxs1.ino`. Only the hardware is stubbed, and flash is modelled as NOR in RAM. Needs clang. See `test/host/README.md`.

### Fixed

Findings from `docs/dev/audit-2026-12.md`; IDs refer to it.

- SysEx import no longer overflows its 4096-byte buffer (M1). Chunks are copied by length up to the first NUL, where the JSON ends; a message over 4095 bytes, or one that fails to allocate, is dropped and logged. Imports past the last pattern slot (127) are dropped instead of writing past `cacheStatus[]`.
- Pattern loads and imports clamp settings that index arrays or divide to the UI's ranges, and skip step entries with an index of 64 or more (M2). Before, an import could write a `StepDatum` at any index up to 255 into the 64-entry `stepData[]`.
- Two step loops no longer overrun `stepData[]` when `firstStep + stepCount` exceeds 64. The UI allows such wrapped play ranges.
- The per-tick step loop in `sequenceModeStandardStep` no longer writes past `stepData[]` (N7). It ran to `firstStep + stepCount` inclusive, so any 64-step pattern wrote `noteStatus` into the members after the array on every tick; wrapped ranges reached up to index 127, into the next channel's `Sequencer`.
- Importing what `exportSysexData` sends restores each pattern to its own slot (N6). The export frames every pattern with a header and a footer message; import treated both as patterns, so each one consumed a slot and stored an empty pattern.
- Removed a use-after-free and double free when re-reading corrupt song or global data (M3).
- Removed per-call heap leaks in the flash code (M4). File names are now string literals.
- RAND33, RAND50 and RAND66 gates use the arpeggio length that HOLD and HALF use. They read an uninitialized value before (L1).
- Holding a channel button in chain mode sets it as master only if it is the held button (L2). Entering pattern select clears the held button (L3).
- Play ranges that wrap past step 64 play through the wrap in every mode, and so do step skips (N5). Before, the clamp after each advance sent wrapped steps back to `firstStep`. Skipping backwards also landed on the wrong step whenever the `uint8_t` step index underflowed. Imported patterns with `stepCount` 0 now load as 1, which avoids a modulo by zero.
- A cache-busy log line printed from a pointer offset into a string literal instead of the cache status (N4).
- Loading a song, global settings or pattern sector with no NUL byte no longer reads past its buffer (N9). The four sector buffers that feed the parser held exactly 4096 bytes, so an unterminated JSON string ran off the end of the heap block. A partly written or corrupt sector is enough.
- Song and global settings loads clamp the values `masterClock` indexes or divides with to the UI ranges (N10): chain master channel 0-3, chain pattern 0-15, tempo 100-100000. A master channel above 3 indexed past `sequenceArray[4]`, a chain pattern of 16 or more indexed past the chain arrays, and a tempo below 100 divided by zero in `changeTempo`.
- Chain mode takes the pulses left before a pattern switch from the master channel of the entry that ended (N11). It read `chainModeMasterChannel[chainModeIndex - 1]`, which is index -1 whenever the chain loops back to entry 0, including on the default chain. On the device that byte is `chainModeIndex`, so channel 0 was used.
- The master clock no longer divides by zero before the second clock pulse (N12), the same defect as N8 in `masterClockPulse`, which runs every 200 us from boot.
- A pattern change set to "ch4 reset" no longer reads past the 4-entry sequencer array (N13). The 1-based trigger setting was used as a 0-based channel, so ch1-ch3 also took the next channel's pulse count.
- The clock port stays an input after power-on when the saved clock mode is "bidirectional input" (N14). `setup()` set it to output after the settings load, so that mode received no clock until the clock menu was changed.
- DIN MIDI clock no longer plays at the wrong tempo after its first clock (N15). The missed-clock check computed `215 * avg_cyccnt` in 32 bits, which wraps once the average passes 166 ms, and the first average is the free-running cycle counter divided by 10. The wrapped bounds could bracket the real interval, so every clock was taken as a missed one and sent twice, and the average was never updated again. In the harness, 5 of 8 start times played at the wrong tempo.
- DIN MIDI clock follows a sudden halving of the source tempo (N16). The missed-clock check averaged only the intervals it did not double, so after a drop to about half tempo it doubled every clock and kept the old tempo indefinitely. Every interval is now averaged; a lost clock costs one 10% step in the average.
- Starting playback before the second clock pulse no longer divides by zero in `getCurrentFrame` (N8). `avgClocksPerPulse` is 0 until then, and the frame offset is now skipped. On the device the 64-bit division goes to libgcc, whose default divide-by-zero handler does not trap, so this was undefined behaviour without a visible fault.
- Every non-void function returns on all paths (U1). The pinned GCC 5.4 happened to return 0 from `channelButtonShortcutHandler`; newer compilers need not.

### Changed

- Removed dead code: `Sequencer::quantizePitch`, `isFrameSwinging`, `getArpStartFrame`, the write-only `swingSwitch`, and `FlashMemory::deleteTest`. None had callers. Each held a defect from the audit: uninitialized scale reads, a misplaced `% 2` in the swing parity test, and a use-after-free. Deleting them was simpler than fixing code that never runs.
- `make release` writes only `flxs1_<V>.hex.zip`. The loose `.hex` duplicated the zip's contents.
- `firmware_files/` now holds only `.hex.zip` files. Deleted the loose `.hex` copies of 20b4, 20b5 and 20b6, and zipped `flxs1_20b2.hex`.
- Removed `firmware_files/archive/` (beta01 to beta19a, firmware18*). The original repo, [cosmikwolf/FLXS1](https://github.com/cosmikwolf/FLXS1), still has it at `7037603`.
- README states the license as GPL v3, matching `License`; it said MIT. Removed the dead zetaohm.com link and the original author's contact note.
- `docs/FLXS1 Manual.md` no longer links to the defunct zetaohm.com. The front-panel image is now `docs/images/FLXS1_Front_PanelOverview.jpg`, extracted from `FLXS1 Manual.pdf` because the web copy was never archived. Firmware downloads point to `firmware_files/`. Removed the Support section and the outdated 2018 PDF export and its stylesheet.
- Removed comments and stale settings from `platformio.ini`. The serial port is now auto-detected; the hardcoded one was a macOS device path. `test_ignore` named a nonexistent `test_desktop`.
- `pio run -t upload` uses `teensy-cli` over USB instead of a J-Link SWD probe, which the board does not need. The device checks for the audit fixes are in `docs/dev/device-test.md`.
- Removed Doxygen: `Doxyfile`, `DoxygenLayout.xml` and the generated `html/` and `latex/`.

## 20b7 (2026-12-10)

Build system only; no source behaviour changes.

- Pin `platform=teensy@4.12.0` (Teensyduino 1.53, GCC 5.4.1). Unpinned, PlatformIO resolved 6.1.0, where `SPIClass` holds a const reference member. Its copy assignment is therefore deleted, and the bundled `lib/SerialFlash` no longer compiles. 4.12.0 was the latest release through the last 2021 commit; the toolchain used for 20b6 was not recorded.
- Build on Linux. Four includes did not match file-name case (`displayModule.h`, `inputModule.h`, `masterClock.h`, `math.h`); case-insensitive macOS filesystems hid this. `git_rev_macro.py` now runs via `python3`, since many systems lack `python`.
- Add `Makefile`. `make` builds `.pio/build/teensy31/firmware.hex` and initializes the `lib/Encoder` submodule. `make release V=<version>` copies it to `firmware_files/`. It refuses on uncommitted tracked changes, because the hex embeds the git revision.
- Remove `Teensy.zip` and `teensy.app` (macOS Teensy Loader, 2016) from the repository and ignore them. PlatformIO installs its own loader.
