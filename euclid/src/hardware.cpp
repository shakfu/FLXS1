#include "hardware.h"
#include "core/scales.h"
#include "core/storage.h"

#include <ADC.h>
#include <EEPROM.h>
#include <Encoder.h>
#include <MIDI.h>
#include <SPI.h>
#include <Zetaohm_AD5676.h>
#include <Zetaohm_MAX7301.h>
#include <Zetaohm_MCP4352.h>

namespace hw {

namespace {

// global.h
constexpr uint8_t kMosiPin = 11, kSpiClockPin = 13;
constexpr uint8_t kMidplaneCs = 0, kBackplaneCs = 33, kDacCs = 2;
constexpr uint8_t kClockPin = 23;
constexpr uint8_t kEncoderLeft = 16, kEncoderRight = 25;
// OutputController.h
constexpr uint8_t kDacCv[4] = {7, 0, 5, 3}; // cv#a, pitch
constexpr uint8_t kDacCc[4] = {1, 6, 2, 4}; // cv#b, accent
// Backplane indexes set up in begin().
constexpr uint8_t kGateIn0 = 4, kLatchReset = 8, kSlewSwitch0 = 9, kEncoderSwitch = 22;
// OutputController::inputRead
const uint8_t kCvPins[4] = {A3, A12, A13, A10};

// Calibration in the Teensy EEPROM, written by the main firmware (FlashMemory::saveCalibrationEEPROM).
// Settings go well past its last byte (57).
constexpr int kSettingsAddress = 1024;

Zetaohm_MAX7301 backplane, midplane;
Zetaohm_AD5676 dac;
Zetaohm_MCP4352 rheo1, rheo2;
ADC adc;
Encoder knob(kEncoderLeft, kEncoderRight);
MIDI_CREATE_INSTANCE(HardwareSerial, Serial3, midiOut);

bool isCalibrated = false;
uint16_t dacNeg[8], dacPos[8];
uint16_t adcPos[4], adcNeg[4], adcOffset[4];
int32_t knobLast = 0;

uint16_t eepromRead16(int address) { return EEPROM.read(address) | EEPROM.read(address + 1) << 8; }

void readCalibration() {
  for (int i = 0; i < 8; i++) {
    dacNeg[i] = 0;
    dacPos[i] = 65535;
  }
  for (int i = 0; i < 4; i++) {
    adcPos[i] = 0;
    adcNeg[i] = 65535;
    adcOffset[i] = 32767;
  }
  isCalibrated = eepromRead16(0) != 0xFFFF;
  if (!isCalibrated) return;
  int a = 2;
  for (int i = 0; i < 4; i++, a += 2) adcPos[i] = eepromRead16(a);
  for (int i = 0; i < 4; i++, a += 2) adcNeg[i] = eepromRead16(a);
  for (int i = 0; i < 4; i++, a += 2) adcOffset[i] = eepromRead16(a);
  for (int i = 0; i < 8; i++, a += 2) dacNeg[i] = eepromRead16(a);
  for (int i = 0; i < 8; i++, a += 2) dacPos[i] = eepromRead16(a);
}

void setDac(uint8_t channel, uint16_t code) {
  // The main firmware writes every DAC value twice (OutputController::setDacVoltage); kept until tested without.
  dac.setVoltage(channel, code);
  dac.setVoltage(channel, code);
}

int32_t mapRange(int32_t x, int32_t inMin, int32_t inMax, int32_t outMin, int32_t outMax) {
  if (inMax == inMin) return outMin;
  return (x - inMin) * (outMax - outMin) / (inMax - inMin) + outMin;
}

} // namespace

volatile bool encoderPressed = false;

void ChipOutputs::gate(uint8_t track, bool on) { backplane.digitalWrite(track, on); }

void ChipOutputs::pitch(uint8_t track, uint8_t note) {
  uint8_t ch = kDacCv[track];
  setDac(ch, euclid::noteToDac(note, dacNeg[ch], dacPos[ch]));
}

void ChipOutputs::accent(uint8_t track, bool on) {
  uint8_t ch = kDacCc[track];
  setDac(ch, euclid::millivoltsToDac(on ? 5000 : 0, dacNeg[ch], dacPos[ch]));
}

void ChipOutputs::noteOn(uint8_t channel, uint8_t note, uint8_t velocity) {
  midiOut.sendNoteOn(note, velocity, channel);
  usbMIDI.sendNoteOn(note, velocity, channel);
  sentUsb = true;
}

void ChipOutputs::noteOff(uint8_t channel, uint8_t note) {
  midiOut.sendNoteOff(note, 0, channel);
  usbMIDI.sendNoteOff(note, 0, channel);
  sentUsb = true;
}

void ChipOutputs::clock(bool on) { digitalWriteFast(kClockPin, on); }

void begin() {
  SPI.begin();
  SPI.setMOSI(kMosiPin);
  SPI.setSCK(kSpiClockPin);

  Serial3.begin(31250);
  Serial3.setTX(8);
  Serial3.setRX(7);
  midiOut.begin(MIDI_CHANNEL_OMNI);
  midiOut.turnThruOff();

  readCalibration();

  // Backplane port map from OutputController::initialize. Unused ports stay as pulled-up inputs.
  backplane.begin(kBackplaneCs);
  static const uint8_t gatePorts[4] = {8, 4, 9, 5};
  for (int i = 0; i < 4; i++) backplane.initPort(i, gatePorts[i], OUTPUT);
  backplane.initPort(17, 6, OUTPUT);
  static const uint8_t gateInPorts[4] = {10, 7, 11, 12};
  for (int i = 0; i < 4; i++) backplane.initPort(kGateIn0 + i, gateInPorts[i], INPUT_PULLUP);
  backplane.initPort(kLatchReset, 27, OUTPUT);
  static const uint8_t slewPorts[8] = {18, 19, 20, 21, 22, 23, 3, 24};
  for (int i = 0; i < 8; i++) backplane.initPort(kSlewSwitch0 + i, slewPorts[i], OUTPUT);
  backplane.initPort(kEncoderSwitch, 14, INPUT_PULLUP);
  static const uint8_t otherPorts[][2] = {{18, 2}, {19, 1}, {20, 26}, {21, 13}, {23, 15},
                                          {24, 16}, {25, 17}, {26, 25}, {27, 0}};
  for (auto &p : otherPorts) backplane.initPort(p[0], p[1], INPUT_PULLUP);
  backplane.updateGpioPinModes();

  dac.begin(kDacCs);
  rheo1.initialize(19);
  rheo2.initialize(18);
  // No slew: switches high disconnect the slew capacitors; rheostats at 0 as in OutputController::noteOn.
  for (int i = 0; i < 4; i++) {
    rheo1.setResistance(i, 0);
    rheo2.setResistance(i, 0);
  }
  for (int i = 0; i < 8; i++) backplane.digitalWrite(kSlewSwitch0 + i, HIGH);
  for (int i = 0; i < 4; i++) backplane.digitalWrite(i, LOW);
  ChipOutputs init;
  for (uint8_t t = 0; t < 4; t++) {
    init.pitch(t, 48); // 0 V
    init.accent(t, false);
  }
  backplane.update();

  pinMode(kClockPin, OUTPUT);
  digitalWriteFast(kClockPin, LOW);

  // Midplane port map from InputModule::initialize, indexed by button number.
  midplane.begin(kMidplaneCs);
  static const uint8_t buttonPorts[28] = {22, 21, 6, 9, 23, 20, 11, 7, 24, 19, 14, 13, 3, 18,
                                          17, 16, 0, 27, 4, 1, 26, 2, 25, 5, 8, 10, 12, 15};
  for (int i = 0; i < 28; i++) midplane.initPort(i, buttonPorts[i], INPUT_PULLUP);
  midplane.updateGpioPinModes();
  midplane.update();

  // ADC settings from flxs1.ino setup().
  adc.adc1->setAveraging(4);
  adc.adc1->setResolution(16);
  adc.adc1->setReference(ADC_REFERENCE::REF_3V3);
  adc.adc1->setConversionSpeed(ADC_CONVERSION_SPEED::VERY_HIGH_SPEED);
  adc.adc1->setSamplingSpeed(ADC_SAMPLING_SPEED::VERY_HIGH_SPEED);
  for (int i = 0; i < 4; i++) pinMode(kCvPins[i], INPUT);

  knobLast = knob.read();
}

bool calibrated() { return isCalibrated; }

uint8_t pollInputs() {
  backplane.update();
  uint8_t rose = 0;
  for (int i = 0; i < 4; i++)
    if (backplane.rose(kGateIn0 + i)) rose |= 1 << i;
  if (backplane.fell(kEncoderSwitch)) encoderPressed = true;
  // The gate inputs hold short pulses in an SR latch until this reset (OutputController::inputRead).
  backplane.digitalWrite(kLatchReset, 1);
  backplane.digitalWrite(kLatchReset, 0);
  return rose;
}

void pollPanel() { midplane.update(); }
bool fell(uint8_t button) { return midplane.fell(button); }
bool pressed(uint8_t button) { return midplane.pressed(button); }

int32_t encoderDetents() {
  int32_t now = knob.read();
  int32_t detents = (now - knobLast) / 4;
  knobLast += detents * 4;
  return detents;
}

int16_t readCv(uint8_t i) {
  // OutputController::inputRead: adcPos is the +5 V reading, adcNeg the -5 V reading.
  int32_t raw = adc.analogRead(kCvPins[i], ADC_1) / 2;
  int32_t v = raw < adcOffset[i] ? mapRange(raw, adcPos[i], adcOffset[i], 1024, 0)
                                 : mapRange(raw, adcOffset[i], adcNeg[i], 0, -1024);
  return v < -1024 ? -1024 : v > 1024 ? 1024 : v;
}

bool loadSettings(euclid::Settings &s) {
  uint8_t image[euclid::kImageSize];
  for (size_t i = 0; i < sizeof image; i++) image[i] = EEPROM.read(kSettingsAddress + i);
  return euclid::deserialize(s, image);
}

void saveSettings(const euclid::Settings &s) {
  uint8_t image[euclid::kImageSize];
  euclid::serialize(s, image);
  for (size_t i = 0; i < sizeof image; i++) EEPROM.update(kSettingsAddress + i, image[i]); // writes changed bytes only
}

} // namespace hw
