# Device test checklist

Checks for the fixes in `audit-2026-12.md` that need the hardware. IDs refer to that file.

## Before flashing

1. Commit. The hex embeds the git revision, and `make release` refuses a dirty tree.
2. Power on with the installed firmware. A calibration warning at boot means the device was never calibrated.
3. Without the warning, note the O/L/H values on the calibration screen. Calibration lives in the Teensy EEPROM, which uploads should not erase. Redoing it needs a voltmeter.
4. Note the version on the boot screen. For rollback, use the release that matches it. A device that shows `20b6-1-g9bf59ef` runs `firmware_files/flxs1_20b6-1-g9bf59ef.hex.zip`. `20b7` was built in this fork and has not run on hardware.

## Upload

`pio run -t upload` uses `teensy_loader_cli`. The first upload downloads the `tool-teensy` package.

- Linux needs the Teensy udev rules: [00-teensy.rules](https://www.pjrc.com/teensy/00-teensy.rules).
- The soft reboot entered the bootloader on 2026-12-11. If the loader waits for the device instead, press the PRGM button behind the front panel with a paperclip, for about 1 s. See "Updating Firmware" in `docs/FLXS1 Manual.md`.
- Teensy Loader also works: load `.pio/build/teensy31/firmware.hex`.

## Checks

| Check | Covers |
|-|-|
| Calibration warning and O/L/H values match the pre-flash state | Regression |
| Boot with existing saves: patterns, song and settings are intact | N9, N10 |
| SysEx export, then import the dump: each pattern returns to its own slot | M1, N6 |
| A play range that wraps past step 64, in each play mode, plus a skip-step gate | N2, N5, N7 |
| Start playback right after power-on: the first steps are on time | N8, N12 |
| A chain whose master channel is not ch1: patterns switch at that channel's end | N11 |
| Pattern change set to "ch4 reset", then ch1-ch3 | N13 |
| Clock mode "bidirectional input", power-cycle, send a clock in | N14 |
| DIN MIDI clock at 120 BPM over several power cycles, then a drop to 60 BPM | N15, N16 |
| USB MIDI clock, and each of gate inputs 1-4 as the clock | Regression |

## Results

### 2026-12-11, `223e4e1-dirty`, flashed over `20b6-1-g9bf59ef`

Panel checks only. No DIN MIDI source, SysEx capture or external clock was used.

| Check | Result |
|-|-|
| Calibration | No warning after flashing. Values not compared with a pre-flash record |
| N9, N10 | Pass |
| M1, N6 | Not run |
| N2, N5, N7 | Pass |
| N8, N12 | Pass |
| N11 | Pass |
| N13 | Pass |
| N14 | Not run: needs an external clock |
| N15, N16 | Not run |
| USB MIDI and gate clocks | Not run |

## Not covered by the host harness

`test/host` cannot show these:

- Interrupt overlap. The DIN MIDI read (priority 10) preempts the master clock (88) and the sequencer (99). The harness runs each interrupt to completion.
- A `sequencerFunc` run longer than its 600 us period.
- CV and gate outputs, clock output, LEDs, display, buttons, encoders, CV inputs and calibration. All are stubbed.
- Real flash timing: saves during playback and staggered pattern loads.
- Stack use in 64 KB of RAM.
- The MIDI library's DIN parser, such as running status. The harness passes bytes to the handlers directly.
- Whether a full pattern fits the device's JSON buffers. The host doubles them.
