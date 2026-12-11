# FLXS1
Firmware for the Zetaohm FLXS1

License: GPL v3 (see `License`)

## Firmwares

This repository builds two firmwares for the same hardware. The device runs one at a time.

| Firmware | Source | What it is |
|-|-|-|
| FLXS1 | `src/` | The original 4-channel step sequencer. Manual: `docs/FLXS1 Manual.md` |
| euclid | `euclid/` | A 4-track Euclidean sequencer with seeded melodies, CV modulation and MIDI out. See `euclid/README.md` |

Both use the toolchain in `packages/`, the libraries in `lib/` and the Zetaohm chip drivers in `src/Zetaohm_*`.

### Switching between them

Flashing one firmware leaves the other's data in place:

- FLXS1 patterns, songs and settings live on the SPI flash chip. euclid does not use it.
- euclid settings live in the Teensy EEPROM from byte 1024. FLXS1 does not read them.
- DAC and CV input calibration lives in the Teensy EEPROM from byte 0. FLXS1 writes it; euclid only reads it, so calibrate under FLXS1.

## Building (Linux, macOS)

Requires git, Python 3 and [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/).

```
uv tool install platformio    # or: pipx install platformio
make                          # FLXS1 -> .pio/build/teensy31/firmware.hex
make euclid                   # euclid -> euclid/.pio/build/euclid/firmware.hex
make release V=20b8           # FLXS1 -> firmware_files/flxs1_20b8.hex.zip
make test                     # builds both; host tests under ASan/UBSan; needs clang
```

The first `make` initializes the `lib/Encoder` submodule and downloads the toolchain into `packages/`.

`make test` runs `test/host` for FLXS1 (SysEx import, song and settings loads, chain playback, MIDI and gate clocks) and `euclid/test` for the euclid core.

## Flashing

Connect the FLXS1 over USB, then:

```
pio run -t upload             # FLXS1
make -C euclid upload         # euclid
```

The first upload downloads `teensy_loader_cli`. On Linux, install PJRC's [udev rules](https://www.pjrc.com/teensy/00-teensy.rules) first. The upload reboots the board into its bootloader over USB. If the loader waits instead, press the PRGM button behind the front panel with a paperclip.

To flash a release, use the matching `.hex.zip` in `firmware_files/` with Teensy Loader; see "Updating Firmware" in the manual.

Device checks for the 2026-12 fixes are in `docs/dev/device-test.md`.
