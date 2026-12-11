# euclid

A 4-track Euclidean sequencer for the FLXS1 hardware. It replaces the FLXS1 firmware on the device. Flash `20b8` to go back; the saved FLXS1 patterns stay on the SPI flash, which euclid does not touch.

## Build and flash

```
make -C euclid          # .pio/build/euclid/firmware.hex
make -C euclid upload   # teensy-cli, as the main firmware
make -C euclid test     # core tests on the host, under ASan and UBSan
```

`make test` at the top level runs these tests too.

## Tracks

Each track plays `hits` hits spread as evenly as possible over `length` steps, as in Toussaint's Euclidean rhythms. On each hit it sets its gate, its pitch CV and its accent CV, and sends a MIDI note.

| Parameter | Range | Meaning |
|-|-|-|
| length | 1-32 | Steps in the pattern |
| hits | 0-32 | Hits in the pattern, at most `length` |
| rotate | 0-31 | Shifts the pattern left |
| accents | 0-32 | Accented hits, spread evenly over the hits |
| divide | 1-16 | Clock steps per pattern step |
| gate % | 1-99 | Gate length, in percent of a pattern step |
| scale | 13 scales | Chromatic, major, the modes, harmonic minor, pentatonics, blues, whole tone |
| root | C-B | Scale root |
| octave | 0-8 | Root octave; 3 puts C at MIDI 48 |
| melody | fixed, up, down, shuffle, random, sequence | How each hit picks its scale degree. Shuffle plays every degree once in an order set by `seed`, then repeats. Sequence gives each hit of the pattern a degree set by `seed`, with repeats and gaps, and repeats every pattern cycle. Random picks anew on every hit |
| seed | 0-999 | Melody of shuffle and sequence. Each track starts with a different seed |
| range | 1-24 | Scale degrees the melody walks over |
| offset | 0-24 | Scale degrees added to every note |
| midi ch | 1-16 | MIDI channel of the track |

Outputs per track:

- Gate: high for `gate %` of the step.
- cv#a: pitch at 1 V/octave, MIDI 48 = 0 V.
- cv#b: 5 V on accented hits, 0 V on other hits.
- MIDI: note on DIN (3.5 mm) and USB; velocity 127 accented, 90 otherwise.

## Global page

| Parameter | Range | Meaning |
|-|-|-|
| tempo | 30-300 BPM | Internal clock, 4 steps per beat |
| clock | internal, gate 1-4 | Clock source; each rising edge on the gate input is one step |
| cvN track | off, 1-4 | Track that CV input N modulates |
| cvN param | any track parameter | Parameter that CV input N modulates |
| cvN depth | -32 to 32 | Change at +5 V, in units of the parameter |

The clock output pulses on every step. MIDI input is ignored.

## Controls

| Control | Action |
|-|-|
| PLAY | Start; pause while running |
| STOP | Stop and rewind to step 1 |
| CH1-CH4 | Select a track |
| SHIFT + CH | Mute or unmute a track |
| Encoder turn | Change the parameter; with SHIFT, 4 at a time (10 for tempo) |
| Encoder push, PGUP | Next parameter; with SHIFT, previous |
| PGDN | Previous parameter |
| MENU | Switch between the track and global pages |
| REC | New random seed for the selected track; fixed, up and down switch to shuffle. Turn the encoder back to return to an earlier seed |
| Step button N | Set the parameter to its minimum plus N-1; with SHIFT, plus 16 more |

The display shows one row per track: tall bars are accented hits, short bars are hits, and the playhead is white. For 2 s after an edit it shows the parameter instead. The step LEDs show the selected track, following the playhead past step 16.

Settings are saved to the Teensy EEPROM 3 s after the last change, at byte 1024. The calibration that the FLXS1 firmware stores at byte 0 is only read.

## Calibration

euclid reads the DAC and CV input calibration from the EEPROM and has no calibration screen. To calibrate, flash the FLXS1 firmware, calibrate, then flash euclid again. Without calibration the boot screen says "not calibrated", and pitch CV will be off by an unknown amount.

## Not yet tested on hardware

- Encoder direction, and which of the PLAY and STOP buttons is which: both are taken from the FLXS1 source.
- Setting all 8 rheostats to 0. The FLXS1 firmware sets them to 255 at boot and changes the cv#a ones for glide; the effect of 0 on cv#b is not known.
- Gate retriggers: a hit during a held gate drops it for the length of one SPI write before raising it again.
- Timing jitter: `Adafruit_NeoPixel::show()` disables interrupts for about 0.9 ms, 30 times a second.
