#pragma once
#include "Arduino.h"
// Host-test shim for ESPmDNS
struct MDNSShim {
  bool begin(const char*) { return true; }
  void addService(const char*, const char*, int) {}
  IPAddress queryHost(const char*, int = 2000) { return IPAddress(); }
};
static MDNSShim MDNS;
