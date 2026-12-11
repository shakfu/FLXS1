# Changelog

Build, tooling and correctness changes. Firmware features are in `docs/releaseNotes.md`.

## Unreleased

### Added

- `make test` builds the SysEx import path for the host under ASan and UBSan and runs `test/host`: import, oversize drop, export-import round trip, and playback of out-of-range data. `make fuzz FUZZ_TIME=<s>` fuzzes the same path with libFuzzer. The harness compiles the real `FlashMemory`, `Sequencer`, ArduinoJson and SerialFlash sources and extracts the handler from `flxs1.ino`. Only the hardware is stubbed, and flash is modelled as NOR in RAM. Needs clang. See `test/host/README.md`.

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
- Removed Doxygen: `Doxyfile`, `DoxygenLayout.xml` and the generated `html/` and `latex/`.

## 20b7 (2026-12-10)

Build system only; no source behaviour changes.

- Pin `platform=teensy@4.12.0` (Teensyduino 1.53, GCC 5.4.1). Unpinned, PlatformIO resolved 6.1.0, where `SPIClass` holds a const reference member. Its copy assignment is therefore deleted, and the bundled `lib/SerialFlash` no longer compiles. 4.12.0 was the latest release through the last 2021 commit; the toolchain used for 20b6 was not recorded.
- Build on Linux. Four includes did not match file-name case (`displayModule.h`, `inputModule.h`, `masterClock.h`, `math.h`); case-insensitive macOS filesystems hid this. `git_rev_macro.py` now runs via `python3`, since many systems lack `python`.
- Add `Makefile`. `make` builds `.pio/build/teensy31/firmware.hex` and initializes the `lib/Encoder` submodule. `make release V=<version>` copies it to `firmware_files/`. It refuses on uncommitted tracked changes, because the hex embeds the git revision.
- Remove `Teensy.zip` and `teensy.app` (macOS Teensy Loader, 2016) from the repository and ignore them. PlatformIO installs its own loader.
