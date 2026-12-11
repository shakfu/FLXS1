// Host stand-in for the Teensy ADC library.
#pragma once
#include <stdint.h>
#define A6 20
#define A7 21
class ADC
{
public:
  int analogRead(uint8_t pin, int adc_num = 0) { (void)pin; (void)adc_num; return 0; }
};
