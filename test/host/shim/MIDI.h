// Host stand-in for the MIDI library: masterClock sends real-time messages, the harness drops them.
#pragma once
#include <Arduino.h>
namespace midi
{
enum MidiType
{
  Clock = 0xF8,
  Start = 0xFA,
};
template <class SerialPort>
class MidiInterface
{
public:
  void sendRealTime(MidiType) {}
  bool read() { return false; }
};
} // namespace midi
