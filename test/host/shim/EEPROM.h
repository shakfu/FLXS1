// Host stand-in: 2 KiB EEPROM in RAM, erased to 0xFF.
#pragma once
#include <stdint.h>
class HostEEPROM
{
public:
  uint8_t read(int address);
  void write(int address, uint8_t value);
  void update(int address, uint8_t value) { write(address, value); }
};
extern HostEEPROM EEPROM;
