// Euclidean sequencer for the FLXS1 hardware.
// The engine runs in a 200 us timer; the panel, CV inputs and storage run in loop().
#include <Arduino.h>
#include <SPI.h>

#include "core/engine.h"
#include "core/ui.h"
#include "hardware.h"
#include "panel.h"

using namespace euclid;

static Settings settings;
static Engine engine(settings);
static Ui ui(settings);
static hw::ChipOutputs outputs;
static InternalClock internalClock;
static IntervalTimer engineTimer;

// Requests from loop() to the engine timer, which owns the engine.
static volatile bool requestStart = false, requestPause = false, requestStop = false;
static volatile bool running = false;

static void engineTick() {
  uint32_t now = micros();
  uint8_t rose = hw::pollInputs();

  if (requestStop || requestPause) {
    engine.stop(outputs, requestStop);
    running = false;
    requestStop = requestPause = false;
  }
  if (requestStart) {
    internalClock.start(now);
    running = true;
    requestStart = false;
  }

  static uint32_t lastEdge = 0, edgePeriod = 125000;
  int16_t source = settings.global[G_CLOCK];
  if (source > 0 && (rose & (1 << (source - 1)))) {
    uint32_t gap = now - lastEdge;
    if (gap >= 1000 && gap <= 2000000) edgePeriod = gap; // ignore the first edge and long pauses
    lastEdge = now;
    if (running) engine.tick(now, edgePeriod, outputs);
  } else if (source == 0 && running) {
    uint32_t period;
    if (internalClock.poll(now, settings.global[G_TEMPO], period)) engine.tick(now, period, outputs);
  }
  engine.update(now, outputs);

  if (outputs.sentUsb) {
    usbMIDI.send_now();
    outputs.sentUsb = false;
  }
}

static void handlePanel(elapsedMillis &sinceEdit) {
  hw::pollPanel();
  bool shift = hw::pressed(hw::SW_SHIFT);

  if (hw::fell(hw::SW_PLAY)) {
    if (running) requestPause = true;
    else requestStart = true;
  }
  if (hw::fell(hw::SW_STOP)) requestStop = true;
  // Selecting a track or muting shows the tracks; the calls below show the parameter.
  for (uint8_t t = 0; t < kTracks; t++)
    if (hw::fell(hw::SW_CH0 + t)) shift ? ui.toggleMute(t) : ui.selectTrack(t);

  uint32_t before = ui.revision();
  if (hw::fell(hw::SW_MENU)) ui.togglePage();
  if (hw::fell(hw::SW_REC)) ui.reseed(micros()); // the press time is the randomness
  if (hw::fell(hw::SW_PGUP)) ui.nextParam(1);
  if (hw::fell(hw::SW_PGDN)) ui.nextParam(-1);
  if (hw::encoderPressed) {
    hw::encoderPressed = false;
    ui.nextParam(shift ? -1 : 1);
  }
  for (uint8_t n = 0; n < 16; n++)
    if (hw::fell(n)) ui.stepButton(n, shift);
  int32_t detents = hw::encoderDetents();
  if (detents) ui.turn(detents, shift);

  if (ui.revision() != before) sinceEdit = 0;
}

void setup() {
  Serial.begin(115200);
  hw::begin();
  panel::begin();
  panel::splash(GIT_REV, hw::calibrated());

  settings.setDefaults();
  hw::loadSettings(settings);

  delay(1500);
  engineTimer.begin(engineTick, 200);
  engineTimer.priority(96);
  // After begin(): before it the timer has no IRQ number, and usingInterrupt() silently ignores it.
  // Without the mask, the timer's SPI writes interrupt the display's and hung the panel.
  SPI.usingInterrupt(engineTimer);
}

void loop() {
  static elapsedMillis sinceEdit = 10000, sinceCv, sinceDisplay, sinceLeds;
  static uint32_t savedRevision = 0;

  while (usbMIDI.read()) {
  } // no MIDI input; drain it

  handlePanel(sinceEdit);

  if (sinceCv >= 2) {
    sinceCv = 0;
    for (uint8_t i = 0; i < kCvInputs; i++) engine.cv[i] = hw::readCv(i);
  }
  if (sinceDisplay >= 40) {
    sinceDisplay = 0;
    panel::drawDisplay(engine, settings, ui, sinceEdit < 2000);
  }
  if (sinceLeds >= 33) {
    sinceLeds = 0;
    panel::drawLeds(engine, settings, ui, running);
  }
  // Save 3 s after the last change, so turning the encoder does not write the EEPROM on every detent.
  if (ui.revision() != savedRevision && sinceEdit >= 3000) {
    hw::saveSettings(settings);
    savedRevision = ui.revision();
  }
}
