#pragma once
#include "Arduino.h"
class Preferences { public: bool begin(const char*, bool=false){return true;} void end(){} bool isKey(const char*){return false;}
  int32_t getInt(const char*,int32_t d=0){return d;} bool getBool(const char*,bool d=false){return d;} uint8_t getUChar(const char*,uint8_t d=0){return d;}
  uint16_t getUShort(const char*,uint16_t d=0){return d;} float getFloat(const char*,float d=0){return d;} int64_t getLong64(const char*,int64_t d=0){return d;}
  size_t getString(const char*,char*,size_t){return 0;}
  uint32_t getUInt(const char*,uint32_t d=0){return d;} size_t putUInt(const char*,uint32_t){return 4;}
  size_t putBool(const char*,bool){return 1;} size_t putUChar(const char*,uint8_t){return 1;} size_t putUShort(const char*,uint16_t){return 1;}
  size_t putFloat(const char*,float){return 4;} size_t putLong64(const char*,int64_t){return 8;} size_t putString(const char*,const char*){return 1;}
  size_t putBytes(const char*,const void*,size_t n){return n;} size_t getBytesLength(const char*){return 0;} size_t getBytes(const char*,void*,size_t){return 0;} };
