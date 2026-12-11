// Host implementations of the Teensy core and hardware the firmware under test calls.
#include <Arduino.h>
#include <EEPROM.h>
#include <SD.h>
#include <SPI.h>
#include <SerialFlash.h>
#include <stdio.h>

#include "host.h"

// Simulated clock. Each read advances it 100 us, so the firmware's busy-waits
// on elapsedMicros timers finish; delay() and host_advance_us() add the rest.
// env_run_clock() turns the per-read advance off, so interrupts keep their intervals.
static uint64_t host_us = 0;
volatile uint32_t host_cycle_count = 0;
volatile uint32_t GPIOC_PDDR = 0;

static uint64_t host_stalled_reads;
void host_advance_us(uint64_t us)
{
  host_stalled_reads = 0;
  host_us += us;
  host_cycle_count += (uint32_t)(us * (F_CPU / 1000000));
}
uint64_t host_now_us(void) { return host_us; }
void host_set_time_us(uint64_t us)
{
  host_us = us;
  host_cycle_count = (uint32_t)(us * (F_CPU / 1000000));
}
static bool host_auto_advance = true;
void host_set_auto_advance(bool on) { host_auto_advance = on; }
uint32_t micros(void)
{
  if (host_auto_advance)
    host_advance_us(100);
  else if (++host_stalled_reads > 10000000)
  {
    fprintf(stderr, "simulated clock stalled: a busy-wait ran with auto-advance off\n");
    abort();
  }
  return (uint32_t)host_us;
}
uint32_t millis(void) { return micros() / 1000; }
void delay(uint32_t ms) { host_advance_us((uint64_t)ms * 1000); }
void delayMicroseconds(uint32_t us) { host_advance_us(us); }

// Deterministic PRNG so a fuzz input always replays the same way.
static uint32_t host_rng = 1;
void randomSeed(uint32_t seed) { host_rng = seed ? seed : 1; }
static uint32_t host_rand(void)
{
  host_rng ^= host_rng << 13;
  host_rng ^= host_rng >> 17;
  host_rng ^= host_rng << 5;
  return host_rng;
}
long random(long howbig) { return howbig <= 0 ? 0 : (long)(host_rand() % (uint32_t)howbig); }
long random(long howsmall, long howbig)
{
  return howsmall >= howbig ? howsmall : howsmall + random(howbig - howsmall);
}
long map(long x, long in_min, long in_max, long out_min, long out_max)
{
  return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

// Pin 23 is the bidirectional clock port; GlobalVariable reads its direction back from GPIOC_PDDR.
void pinMode(uint8_t pin, uint8_t mode)
{
  if (pin == 23)
    GPIOC_PDDR = mode == OUTPUT ? (GPIOC_PDDR | CORE_PIN23_BITMASK) : (GPIOC_PDDR & ~CORE_PIN23_BITMASK);
}
void digitalWrite(uint8_t, uint8_t) {}
uint8_t digitalRead(uint8_t) { return 0; }
int analogRead(uint8_t) { return 0; }

extern "C" char *ultoa(unsigned long val, char *buf, int radix)
{
  char tmp[33];
  int i = 0;
  do
  {
    unsigned d = val % radix;
    tmp[i++] = d < 10 ? '0' + d : 'a' + d - 10;
    val /= radix;
  } while (val);
  for (int j = 0; j < i; j++)
    buf[j] = tmp[i - 1 - j];
  buf[i] = '\0';
  return buf;
}
extern "C" char *ltoa(long val, char *buf, int radix)
{
  if (val < 0 && radix == 10)
  {
    buf[0] = '-';
    ultoa(-(unsigned long)val, buf + 1, radix);
    return buf;
  }
  return ultoa((unsigned long)val, buf, radix);
}
extern "C" char *utoa(unsigned val, char *buf, int radix) { return ultoa(val, buf, radix); }
extern "C" char *itoa(int val, char *buf, int radix) { return ltoa(val, buf, radix); }
extern "C" char *dtostrf(float val, int width, unsigned int precision, char *buf)
{
  sprintf(buf, "%*.*f", width, precision, (double)val);
  return buf;
}

HostSerial Serial;
HardwareSerial Serial3;
static bool host_verbose = getenv("FLXS1_HOST_VERBOSE") != NULL;
size_t HostSerial::write(uint8_t c)
{
  if (host_verbose)
    fputc(c, stderr);
  return 1;
}
size_t HostSerial::write(const uint8_t *buffer, size_t size)
{
  if (host_verbose)
    fwrite(buffer, 1, size, stderr);
  return size;
}


// usb_midi_send_sysex_add_term_bytes() wraps the data in F0 ... F7.
// The receiver sees each call as one message, so keep the boundaries.
static std::vector<std::vector<uint8_t> > midi_out;
HostUsbMidi usbMIDI;
void HostUsbMidi::sendSysEx(uint32_t length, const uint8_t *data, bool hasTerm, uint8_t)
{
  std::vector<uint8_t> msg;
  if (!hasTerm)
    msg.push_back(0xF0);
  msg.insert(msg.end(), data, data + length);
  if (!hasTerm)
    msg.push_back(0xF7);
  midi_out.push_back(msg);
}
std::vector<std::vector<uint8_t> > &host_midi_out(void) { return midi_out; }

HostSD SD;
HostSpiRegs KINETISK_SPI0;
SPIClass SPI;

static uint8_t eeprom_data[2048];
static bool eeprom_init = false;
uint8_t HostEEPROM::read(int address)
{
  if (!eeprom_init)
  {
    memset(eeprom_data, 0xFF, sizeof(eeprom_data));
    eeprom_init = true;
  }
  return eeprom_data[address];
}
void HostEEPROM::write(int address, uint8_t value)
{
  read(0);
  eeprom_data[address] = value;
}
HostEEPROM EEPROM;

// SerialFlash chip layer as NOR flash in RAM: erase sets 0xFF, programming clears bits.
// lib/SerialFlash/SerialFlashDirectory.cpp provides the file system on top.
// Size assumes a 16 MiB Winbond W25Q128 (ID EF 40 18).
static const uint32_t FLASH_SIZE = 16u << 20;
static uint8_t *flash_data = NULL;
static uint8_t *flash_snapshot = NULL;
static uint32_t dirty_lo = 0xFFFFFFFF, dirty_hi = 0;

uint16_t SerialFlashChip::dirindex = 0;
uint8_t SerialFlashChip::flags = 0;
uint8_t SerialFlashChip::busy = 0;
SerialFlashChip SerialFlash;

bool SerialFlashChip::begin(SPIClass &, uint8_t) { return begin(); }
bool SerialFlashChip::begin(uint8_t)
{
  if (!flash_data)
  {
    flash_data = (uint8_t *)malloc(FLASH_SIZE);
    memset(flash_data, 0xFF, FLASH_SIZE);
  }
  return true;
}
uint32_t SerialFlashChip::capacity(const uint8_t *id) { return 1ul << id[2]; }
uint32_t SerialFlashChip::blockSize() { return 65536; }
void SerialFlashChip::sleep() {}
void SerialFlashChip::wakeup() {}
void SerialFlashChip::reset() {}
void SerialFlashChip::readID(uint8_t *buf)
{
  buf[0] = 0xEF;
  buf[1] = 0x40;
  buf[2] = 0x18;
}
void SerialFlashChip::readSerialNumber(uint8_t *buf) { memset(buf, 0, 8); }
bool SerialFlashChip::ready() { return true; }
void SerialFlashChip::wait() {}

// Out-of-range addresses abort: the real chip would wrap, which hides the bug.
static void flash_check(uint32_t addr, uint32_t len)
{
  if (!flash_data || addr > FLASH_SIZE || len > FLASH_SIZE - addr)
  {
    fprintf(stderr, "SerialFlash access out of range: addr %u len %u\n", addr, len);
    abort();
  }
}
static void flash_dirty(uint32_t addr, uint32_t len)
{
  if (addr < dirty_lo)
    dirty_lo = addr;
  if (addr + len > dirty_hi)
    dirty_hi = addr + len;
}
void SerialFlashChip::read(uint32_t addr, void *buf, uint32_t len)
{
  flash_check(addr, len);
  memcpy(buf, flash_data + addr, len);
}
void SerialFlashChip::write(uint32_t addr, const void *buf, uint32_t len)
{
  flash_check(addr, len);
  flash_dirty(addr, len);
  const uint8_t *src = (const uint8_t *)buf;
  for (uint32_t i = 0; i < len; i++)
    flash_data[addr + i] &= src[i];
}
static void flash_erase(uint32_t addr, uint32_t size)
{
  addr &= ~(size - 1);
  flash_check(addr, size);
  flash_dirty(addr, size);
  memset(flash_data + addr, 0xFF, size);
}
void SerialFlashChip::eraseAll() { flash_erase(0, FLASH_SIZE); }
void SerialFlashChip::eraseBlock(uint32_t addr) { flash_erase(addr, blockSize()); }
void SerialFlashChip::eraseBlock4k(uint32_t addr) { flash_erase(addr, 4096); }
void SerialFlashChip::eraseBlock32k(uint32_t addr) { flash_erase(addr, 32768); }
void SerialFlashChip::eraseBlock64k(uint32_t addr) { flash_erase(addr, 65536); }

void host_flash_snapshot(void)
{
  if (!flash_snapshot)
    flash_snapshot = (uint8_t *)malloc(FLASH_SIZE);
  memcpy(flash_snapshot, flash_data, FLASH_SIZE);
  dirty_lo = 0xFFFFFFFF;
  dirty_hi = 0;
}
void host_flash_restore(void)
{
  if (dirty_lo < dirty_hi)
    memcpy(flash_data + dirty_lo, flash_snapshot + dirty_lo, dirty_hi - dirty_lo);
  dirty_lo = 0xFFFFFFFF;
  dirty_hi = 0;
}
