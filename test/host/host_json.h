// Force-included into firmware sources. Every ArduinoJson node is exactly twice
// its Teensy size on x86_64 (ListNode<JsonVariant> is 12 bytes on ARM, 24 here),
// so a doubled StaticJsonBuffer holds what the device's buffer holds.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
template <size_t CAPACITY>
class HostStaticJsonBuffer : public ArduinoJson::StaticJsonBuffer<2 * CAPACITY>
{
};
#define StaticJsonBuffer HostStaticJsonBuffer
