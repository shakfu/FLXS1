// Host stand-in: FlashMemory declares functions taking an SD File.
#pragma once
#include "Arduino.h"
class File
{
public:
  operator bool() { return false; }
  const char *name() { return ""; }
  bool isDirectory() { return false; }
  File openNextFile() { return File(); }
  void rewindDirectory() {}
  uint32_t size() { return 0; }
  void close() {}
};
class HostSD
{
public:
  File open(const char *, uint8_t = 0) { return File(); }
  bool remove(const char *) { return false; }
  bool rmdir(const char *) { return false; }
};
extern HostSD SD;
