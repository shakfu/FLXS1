// Host stand-in: the firmware headers only name these types.
#pragma once
class HardwareSerial
{
};
namespace midi
{
template <class SerialPort>
class MidiInterface
{
};
} // namespace midi
