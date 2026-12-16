#pragma once
#include "WiFi.h"
class WiFiUDP { public: int begin(int){return 1;} void beginPacket(IPAddress,int){} void print(const char*){} void endPacket(){} int parsePacket(){return 0;}
  int read(uint8_t*,size_t){return 0;} IPAddress remoteIP(){return IPAddress();} void stop(){} };
