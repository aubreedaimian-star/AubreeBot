#pragma once
#include "Arduino.h"
struct TwoWire { void begin(int,int){} void setClock(uint32_t){} void beginTransmission(uint8_t){} uint8_t endTransmission(bool=true){return 0;}
  size_t write(uint8_t){return 1;} uint8_t requestFrom(uint8_t,uint8_t){return 0;} int available(){return 0;} int read(){return -1;} };
extern TwoWire Wire;
