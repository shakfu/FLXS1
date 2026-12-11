# Device test checklist

Checks for the fixes in `audit-2026-12.md` that need the hardware. IDs refer to that file.

## Before flashing

1. Commit. The hex embeds the git revision, and `make release` refuses a dirty tree.
2. Back up patterns with the installed firmware's SysEx export.
3. Keep `firmware_files/flxs1_20b7.hex.zip` for rollback.

## Upload

`pio run -t upload` uses `teensy_loader_cli`. The first upload downloads the `tool-teensy` package.

- Linux needs the Teensy udev rules: [00-teensy.rules](https://www.pjrc.com/teensy/00-teensy.rules).
- When the loader waits for the device, press the PRGM button behind the front panel with a paperclip, for about 1 s. See "Updating Firmware" in `docs/FLXS1 Manual.md`.
- Teensy Loader also works: load `.pio/build/teensy31/firmware.hex`.

## Checks

| Check | Covers |
|-|-|
| Boot with existing saves: patterns, song and settings are intact | N9, N10 |
| SysEx export, then import the dump: each pattern returns to its own slot | M1, N6 |
| A play range that wraps past step 64, in each play mode, plus a skip-step gate | N2, N5, N7 |
| Start playback right after power-on: the first steps are on time | N8, N12 |
| A chain whose master channel is not ch1: patterns switch at that channel's end | N11 |
| Pattern change set to "ch4 reset", then ch1-ch3 | N13 |
| Clock mode "bidirectional input", power-cycle, send a clock in | N14 |
| DIN MIDI clock at 120 BPM over several power cycles, then a drop to 60 BPM | N15, N16 |
| USB MIDI clock, and each of gate inputs 1-4 as the clock | Regression |

## Not covered by the host harness

`test/host` cannot show these:

- Interrupt overlap. The DIN MIDI read (priority 10) preempts the master clock (88) and the sequencer (99). The harness runs each interrupt to completion.
- A `sequencerFunc` run longer than its 600 us period.
- CV and gate outputs, clock output, LEDs, display, buttons, encoders, CV inputs and calibration. All are stubbed.
- Real flash timing: saves during playback and staggered pattern loads.
- Stack use in 64 KB of RAM.
- The MIDI library's DIN parser, such as running status. The harness passes bytes to the handlers directly.
- Whether a full pattern fits the device's JSON buffers. The host doubles them.
