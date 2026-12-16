#pragma once
// SHT3X on the shared I2C bus: non-blocking single-shot measurement every 5 s,
// CRC check, plausibility check, stale-data detection and automatic re-detection.
#include <Arduino.h>

namespace env {

struct Reading {
  float rawC, offsetC;
  bool calibrated;
  bool valid;          // fresh (< ENV_STALE_MS) and passed CRC + range checks
  float tempC;
  float humidity;
  uint32_t ageMs;      // since last good reading (UINT32_MAX if never)
};

void begin();
void update(uint32_t now);          // call from loop() (same task as the display: one I2C owner)
Reading read();
bool sensorPresent();
uint8_t address();
const char* lastError();
uint32_t goodCount();
uint32_t failCount();

// pure helpers (unit tested on the host)
uint8_t crc8(const uint8_t* d, int n);
bool decode(const uint8_t raw[6], float& t, float& h);

// one point per minute, oldest first. Returns number of points copied.
int history(float* temps, float* hums, uint32_t* ageSec, int max);

}  // namespace env
