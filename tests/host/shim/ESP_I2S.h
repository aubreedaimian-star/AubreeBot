#pragma once
#include "Arduino.h"
enum i2s_mode_t { I2S_MODE_STD }; enum i2s_data_bit_width_t { I2S_DATA_BIT_WIDTH_16BIT=16, I2S_DATA_BIT_WIDTH_32BIT=32 }; enum i2s_slot_mode_t { I2S_SLOT_MODE_MONO=1, I2S_SLOT_MODE_STEREO=2 };
class I2SClass { public: void setPins(int8_t,int8_t,int8_t,int8_t=-1,int8_t=-1){} bool begin(i2s_mode_t,uint32_t,i2s_data_bit_width_t,i2s_slot_mode_t,int8_t=-1){return true;}
  void setTimeout(unsigned long){} size_t readBytes(char*,size_t){return 0;} size_t write(const uint8_t*,size_t n){return n;} };
