#pragma once
// Pure logic (no hardware) so it can be unit-tested on a PC.
#include <stdint.h>
#include <math.h>

namespace nodelogic {
inline uint8_t nextProfile(uint8_t current,bool first,bool second){return second && (!first || !current) ? 1 : 0;}
inline bool readyForPress(bool sensor,bool idle,bool unlocked,bool observing,bool storage){return sensor && idle && unlocked && !observing && storage;}

inline uint8_t crc8(const uint8_t* d, int n) {            // Dallas/Maxim CRC-8 (poly 0x8C reflected)
  uint8_t crc = 0;
  for (int i = 0; i < n; i++) {
    uint8_t b = d[i];
    for (int k = 0; k < 8; k++) {
      uint8_t mix = (crc ^ b) & 1;
      crc >>= 1;
      if (mix) crc ^= 0x8C;
      b >>= 1;
    }
  }
  return crc;
}

// DS18B20 scratchpad (9 bytes) -> degrees C. Rejects bad CRC, the 85.0 power-on value, and impossible values.
inline bool decodeScratchpad(const uint8_t sp[9], float& tC) {
  if (crc8(sp, 8) != sp[8]) return false;
  int16_t raw = (int16_t)((sp[1] << 8) | sp[0]);
  if (raw == 0x0550 && sp[2] == 0x4B && sp[3] == 0x46) return false;   // 85.0 C reset value with default alarm regs
  float t = raw / 16.0f;
  if (t < -55.0f || t > 125.0f) return false;
  tC = t;
  return true;
}

// DHT22 / AM2302 frame (5 bytes) -> degrees C and %RH. Rejects bad checksum and impossible values.
inline bool decodeDht22(const uint8_t d[5], float& tC, float& rh) {
  if ((uint8_t)(d[0] + d[1] + d[2] + d[3]) != d[4]) return false;
  float h = ((d[0] << 8) | d[1]) / 10.0f;
  float t = (((d[2] & 0x7F) << 8) | d[3]) / 10.0f;
  if (d[2] & 0x80) t = -t;
  if (h < 0.0f || h > 100.0f || t < -40.0f || t > 80.0f) return false;
  tC = t; rh = h;
  return true;
}

inline uint32_t angleToUs(int deg, int usAt0, int usAt180) {
  if (deg < 0) deg = 0;
  if (deg > 180) deg = 180;
  return (uint32_t)(usAt0 + (long)(usAt180 - usAt0) * deg / 180);
}

inline uint32_t usToDuty(uint32_t us, int bits, int hz) {   // PWM duty for a pulse of `us` microseconds
  uint32_t period = 1000000UL / hz;
  return (uint32_t)(((uint64_t)us * ((1ULL << bits) - 1)) / period);
}

inline int clampAngle(int deg, int lo, int hi) { return deg < lo ? lo : deg > hi ? hi : deg; }

// May a press be started now? Never within lockoutMs of the previous press (millis wraps handled).
inline bool pressAllowed(bool everPressed, uint32_t now, uint32_t lastPress, uint32_t lockoutMs, uint32_t& waitMs) {
  waitMs = 0;
  if (!everPressed) return true;
  uint32_t since = (int32_t)(now - lastPress) < 0 ? 0 : now - lastPress;   // lastPress slightly in the future (stale 'now') counts as 0
  if (since >= lockoutMs) return true;
  waitMs = lockoutMs - since;
  return false;
}

enum Verdict : uint8_t { V_NONE, V_WATCHING, V_CONFIRMED, V_NO_RISE, V_NO_DATA };

inline const char* verdictName(Verdict v) {
  static const char* n[] = {"none", "watching", "confirmed", "no_rise", "no_data"};
  return n[v];
}

// baseline = radiator temp at the press. Needs `rise` degrees within `window` ms. Missing data is "no_data", never a guess.
inline Verdict evaluate(bool pressed, bool baselineValid, float baseline, bool nowValid, float nowC,
                        uint32_t sincePressMs, float rise, uint32_t windowMs, float& maxRiseSoFar) {
  if (!pressed) return V_NONE;
  if (!baselineValid) return V_NO_DATA;
  if (sincePressMs <= windowMs && nowValid && nowC - baseline > maxRiseSoFar) maxRiseSoFar = nowC - baseline;
  if (maxRiseSoFar >= rise) return V_CONFIRMED;
  if (sincePressMs >= windowMs) return nowValid ? V_NO_RISE : V_NO_DATA;
  return V_WATCHING;
}

}  // namespace nodelogic
