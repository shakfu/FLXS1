// Host stand-in for the Teensy 3 core: only what the firmware under test uses.
#ifndef HOST_ARDUINO_H
#define HOST_ARDUINO_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <utility>
// glibc lacks these newlib conversions; the core's String uses them.
extern "C" char *utoa(unsigned val, char *buf, int radix);
extern "C" char *itoa(int val, char *buf, int radix);
#include "avr_functions.h"
#include "WString.h"
#include "Print.h"

typedef uint8_t byte;
typedef bool boolean;

#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2

// Same shape as the core's C++11 min/max in wiring.h.
template <class A, class B>
constexpr auto min(A &&a, B &&b) -> decltype(a < b ? std::forward<A>(a) : std::forward<B>(b))
{
  return a < b ? std::forward<A>(a) : std::forward<B>(b);
}
template <class A, class B>
constexpr auto max(A &&a, B &&b) -> decltype(a < b ? std::forward<A>(b) : std::forward<B>(a))
{
  return a < b ? std::forward<B>(b) : std::forward<A>(a);
}
#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))

uint32_t millis(void);
uint32_t micros(void);
void delay(uint32_t ms);
void delayMicroseconds(uint32_t us);
long random(long howbig);
long random(long howsmall, long howbig);
void randomSeed(uint32_t seed);
long map(long x, long in_min, long in_max, long out_min, long out_max);
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
uint8_t digitalRead(uint8_t pin);
int analogRead(uint8_t pin);
static inline void digitalWriteFast(uint8_t pin, uint8_t val) { digitalWrite(pin, val); }
extern volatile uint32_t GPIOC_PDDR;
#define CORE_PIN23_BITMASK (1 << 2)
static inline void noInterrupts(void) {}
static inline void interrupts(void) {}

extern volatile uint32_t host_cycle_count;
#define ARM_DWT_CYCCNT host_cycle_count
#define F_CPU 120000000

// Serial output is dropped unless FLXS1_HOST_VERBOSE is set.
class HostSerial : public Print
{
public:
  void begin(uint32_t) {}
  size_t write(uint8_t c);
  size_t write(const uint8_t *buffer, size_t size);
  using Print::write;
  operator bool() { return true; }
};
extern HostSerial Serial;

// The DIN MIDI UART. firmware_env delivers MIDI bytes to the handlers directly, so it stays empty.
class HardwareSerial
{
public:
  int available() { return 0; }
};
extern HardwareSerial Serial3;

// Records what the firmware sends, framed as the core frames it.
class HostUsbMidi
{
public:
  void sendSysEx(uint32_t length, const uint8_t *data, bool hasTerm = false, uint8_t cable = 0);
};
extern HostUsbMidi usbMIDI;

// Same interface as the core's elapsedMillis.h, which includes the core Arduino.h.
class elapsedMillis
{
  uint32_t ms;

public:
  elapsedMillis(void) { ms = millis(); }
  elapsedMillis(uint32_t val) { ms = millis() - val; }
  operator uint32_t() const { return millis() - ms; }
  elapsedMillis &operator=(uint32_t val) { ms = millis() - val; return *this; }
};
class elapsedMicros
{
  uint32_t us;

public:
  elapsedMicros(void) { us = micros(); }
  elapsedMicros(uint32_t val) { us = micros() - val; }
  operator uint32_t() const { return micros() - us; }
  elapsedMicros &operator=(uint32_t val) { us = micros() - val; return *this; }
};

#endif
