# Changelog

Build and tooling changes. Firmware features are in `docs/releaseNotes.md`.

## Unreleased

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
