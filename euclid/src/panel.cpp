#include "panel.h"
#include "core/params.h"

#include <Adafruit_NeoPixel.h>
#include <SSD_13XX.h>
#include "_fonts/Visitor_18.c"
#include "_fonts/a04b03.c"

namespace panel {

using namespace euclid;

namespace {

// displayModule.h and LEDArray.h
constexpr uint8_t kLcdCs = 6, kLcdDc = 10, kLcdRst = 9, kLedPin = 5;
const uint8_t kLedSteps[16] = {2, 3, 4, 5, 7, 8, 9, 10, 12, 13, 14, 15, 17, 18, 19, 20};
const uint8_t kLedChannels[4] = {1, 6, 11, 16};
constexpr uint8_t kLedPlay = 0;

constexpr uint16_t kBlack = 0x0000, kWhite = 0xFFFF, kGray = 0x4208, kDark = 0x2104;
const uint16_t kTrackColor[kTracks] = {0xFD20, 0x07FF, 0xF81F, 0xAFE5}; // orange, cyan, magenta, green
const uint8_t kTrackRgb[kTracks][3] = {{255, 80, 0}, {0, 200, 255}, {255, 0, 160}, {120, 255, 0}};

// Rows of 24 px; cells start right of the track number.
constexpr int16_t kRowHeight = 24, kCellsX = 12, kCellsWidth = 116;

SSD_13XX oled(kLcdCs, kLcdDc, kLcdRst);
Adafruit_NeoPixel leds(23, kLedPin, NEO_GRBW + NEO_KHZ800);

// What is on the screen, so only changed cells are redrawn.
struct Row {
  int8_t pos = -2;
  uint8_t len = 0, hits = 0, rot = 0, accents = 0;
  bool selected = false, muted = false;
};
Row shown[kTracks];
bool showingEdit = false;
uint32_t shownRevision = 0xFFFFFFFF;

void drawCell(uint8_t t, uint8_t i, const Row &r, bool playhead) {
  int16_t w = kCellsWidth / r.len;
  int16_t x = kCellsX + i * w, y = t * kRowHeight;
  oled.fillRect(x, y + 2, w, kRowHeight - 4, kBlack);
  bool hit = isHit(i, r.len, r.hits, r.rot);
  uint16_t color = r.muted ? kGray : kTrackColor[t];
  if (hit) {
    uint8_t hitIndex = 0;
    for (uint8_t j = 0; j < i; j++) hitIndex += isHit(j, r.len, r.hits, r.rot);
    int16_t h = isHit(hitIndex, r.hits, r.accents, 0) ? 18 : 12;
    oled.fillRect(x, y + kRowHeight - 3 - h, w > 1 ? w - 1 : 1, h, playhead ? kWhite : color);
  } else {
    oled.fillRect(x, y + kRowHeight - 5, w > 1 ? w - 1 : 1, 2, playhead ? kWhite : kDark);
  }
}

void drawLabel(uint8_t t, const Row &r) {
  int16_t y = t * kRowHeight;
  oled.fillRect(0, y, kCellsX, kRowHeight, r.selected ? kTrackColor[t] : kBlack);
  oled.setFont(&a04b03);
  oled.setTextColor(r.selected ? kBlack : (r.muted ? kGray : kTrackColor[t]));
  oled.setCursor(3, y + 8);
  oled.print(t + 1);
}

void drawEdit(const Settings &s, const Ui &ui) {
  char value[16];
  formatValue(value, sizeof value, ui.page() == PAGE_GLOBAL, ui.param(), ui.value());
  oled.fillScreen(kBlack);
  oled.setFont(&a04b03);
  if (ui.page() == PAGE_TRACK) {
    oled.setTextColor(kTrackColor[ui.track()]);
    oled.setCursor(4, 6);
    oled.print("track ");
    oled.print(ui.track() + 1);
    if (s.muted & (1 << ui.track())) oled.print("  muted");
  } else {
    oled.setTextColor(kWhite);
    oled.setCursor(4, 6);
    oled.print("global");
  }
  oled.setFont(&Visitor_18);
  oled.setTextColor(kGray);
  oled.setCursor(4, 30);
  oled.print(ui.info().name);
  oled.setTextColor(kWhite);
  oled.setCursor(4, 60);
  oled.print(value);
}

} // namespace

void begin() {
  oled.begin();
  oled.setBrightness(16); // as the main firmware
  oled.setTextWrap(false);
  oled.fillScreen(kBlack);
  leds.setBrightness(200);
  leds.begin();
  leds.show();
}

void splash(const char *version, bool calibrated) {
  oled.fillScreen(kBlack);
  oled.setFont(&Visitor_18);
  oled.setTextColor(kTrackColor[0]);
  oled.setCursor(4, 20);
  oled.print("euclid");
  oled.setFont(&a04b03);
  oled.setTextColor(kGray);
  oled.setCursor(4, 50);
  oled.print(version);
  if (!calibrated) {
    oled.setTextColor(0xF800);
    oled.setCursor(4, 70);
    oled.print("not calibrated");
  }
}

void drawDisplay(const Engine &engine, const Settings &s, const Ui &ui, bool editing) {
  if (editing) {
    if (!showingEdit || ui.revision() != shownRevision) drawEdit(s, ui);
    showingEdit = true;
    shownRevision = ui.revision();
    return;
  }
  if (showingEdit) {
    oled.fillScreen(kBlack);
    for (auto &r : shown) r = Row();
    showingEdit = false;
  }
  for (uint8_t t = 0; t < kTracks; t++) {
    Row now;
    now.len = engine.effective(t, T_LENGTH);
    now.hits = engine.effective(t, T_HITS);
    now.rot = engine.effective(t, T_ROTATION);
    now.accents = engine.effective(t, T_ACCENTS);
    now.selected = ui.track() == t;
    now.muted = s.muted & (1 << t);
    int8_t pos = engine.position(t);
    now.pos = pos >= 0 && pos < now.len ? pos : -1;
    Row &old = shown[t];
    bool layout = now.len != old.len || now.hits != old.hits || now.rot != old.rot ||
                  now.accents != old.accents || now.muted != old.muted;
    if (layout) {
      oled.fillRect(kCellsX, t * kRowHeight, 128 - kCellsX, kRowHeight, kBlack);
      for (uint8_t i = 0; i < now.len; i++) drawCell(t, i, now, i == now.pos);
    } else if (now.pos != old.pos) {
      if (old.pos >= 0) drawCell(t, old.pos, now, false);
      if (now.pos >= 0) drawCell(t, now.pos, now, true);
    }
    if (layout || now.selected != old.selected) drawLabel(t, now);
    old = now;
  }
}

void drawLeds(const Engine &engine, const Settings &s, const Ui &ui, bool running) {
  uint8_t t = ui.track();
  uint8_t len = engine.effective(t, T_LENGTH), hits = engine.effective(t, T_HITS);
  uint8_t rot = engine.effective(t, T_ROTATION);
  int8_t pos = engine.position(t);
  uint8_t page = pos > 0 ? pos / 16 : 0; // follow the playhead on patterns over 16 steps
  const uint8_t *c = kTrackRgb[t];
  for (uint8_t i = 0; i < 16; i++) {
    uint8_t step = page * 16 + i;
    uint32_t color = 0;
    if (step == pos) color = leds.Color(0, 0, 0, 255);
    else if (step < len && isHit(step, len, hits, rot)) color = leds.Color(c[0] / 4, c[1] / 4, c[2] / 4, 0);
    else if (step < len) color = leds.Color(0, 0, 0, 4);
    leds.setPixelColor(kLedSteps[i], color);
  }
  for (uint8_t i = 0; i < kTracks; i++) {
    const uint8_t *ci = kTrackRgb[i];
    uint8_t div = i == t ? 1 : 8;
    uint32_t color = (s.muted & (1 << i)) ? leds.Color(40 / div + 4, 0, 0, 0)
                                           : leds.Color(ci[0] / div, ci[1] / div, ci[2] / div, 0);
    if (engine.gateOn(i) && !(s.muted & (1 << i))) color = leds.Color(ci[0], ci[1], ci[2], 60);
    leds.setPixelColor(kLedChannels[i], color);
  }
  leds.setPixelColor(kLedPlay, running ? leds.Color(0, 120, 0, 0) : leds.Color(20, 0, 0, 0));
  leds.show();
}

} // namespace panel
