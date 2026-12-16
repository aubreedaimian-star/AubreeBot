#pragma once
// Pure logic for the laser distance sensor (no hardware, unit tested on a PC).
// A "reading" is either invalid (timeout / bus error), out of range, or a distance in mm.
#include <stdint.h>
#include "config.h"

namespace proxlogic {

// Raw VL53L0X values 8190 / 8191 / 65535 mean "no target in range"; anything above the reliable range too.
inline uint16_t normalise(uint16_t rawMm) {
  return rawMm > PROX_VALID_MAX_MM ? (uint16_t)PROX_FAR_MM : rawMm;
}

inline uint16_t median5(const uint16_t v[5]) {
  uint16_t a[5];
  for (int i = 0; i < 5; i++) a[i] = v[i];
  for (int i = 1; i < 5; i++) {                       // insertion sort, 5 elements
    uint16_t k = a[i];
    int j = i - 1;
    while (j >= 0 && a[j] > k) { a[j + 1] = a[j]; j--; }
    a[j + 1] = k;
  }
  return a[2];
}

enum Event : uint8_t { EV_NONE, EV_ARRIVED, EV_LEFT };

struct Tracker {
  uint16_t buf[5] = {0, 0, 0, 0, 0};
  uint8_t count = 0, idx = 0;
  bool haveSample = false, everOk = false;
  uint32_t lastSampleAt = 0;
  uint16_t lastRaw = PROX_FAR_MM;                      // newest normalised reading (not filtered)
  uint16_t mm = PROX_FAR_MM;                           // median-filtered distance
  uint8_t hits = 0;                                    // consecutive readings nearer than the obstacle limit
  bool near = false;
  uint32_t nearSince = 0, farSince = 0;                // 0 = timer not running

  void reset() { *this = Tracker(); }

  // valid=false: timeout or bus error. Missing data is never turned into a distance.
  Event feed(uint32_t now, bool valid, uint16_t rawMm) {
    if (!valid) return EV_NONE;
    uint16_t d = normalise(rawMm);
    haveSample = everOk = true;
    lastSampleAt = now;
    lastRaw = d;
    buf[idx] = d;
    idx = (idx + 1) % 5;
    if (count < 5) count++;
    if (count < 3) { mm = d; }                         // not enough history for a median yet
    else {
      uint16_t t[5];
      for (int i = 0; i < 5; i++) t[i] = buf[i < count ? i : 0];
      mm = median5(t);
    }
    hits = (d < PROX_OBSTACLE_MM) ? (hits < 255 ? hits + 1 : hits) : 0;

    Event ev = EV_NONE;
    if (!near) {
      if (mm <= PROX_NEAR_MM) {
        if (!nearSince) nearSince = now ? now : 1;
        if (now - nearSince >= PROX_NEAR_CONFIRM_MS) { near = true; nearSince = 0; farSince = 0; ev = EV_ARRIVED; }
      } else nearSince = 0;
    } else {
      if (mm > PROX_NEAR_MM + PROX_NEAR_HYST_MM) {
        if (!farSince) farSince = now ? now : 1;
        if (now - farSince >= PROX_FAR_CONFIRM_MS) { near = false; farSince = 0; nearSince = 0; ev = EV_LEFT; }
      } else farSince = 0;
    }
    return ev;
  }

  bool fresh(uint32_t now) const { return haveSample && (uint32_t)(now - lastSampleAt) <= PROX_STALE_MS; }
  bool obstacle(uint32_t now) const { return fresh(now) && hits >= PROX_OBSTACLE_HITS; }
};

// "She got up": the robot must first see an empty / far scene, then somebody comes close and stays.
// A fixed object that is always near (a wall, the person already standing by the robot) never confirms.
struct WakeGate {
  bool active = false, sawFar = false, confirmed = false;
  uint32_t farSince = 0, nearSince = 0;

  void begin() { *this = WakeGate(); active = true; }
  void end() { *this = WakeGate(); }

  void update(uint32_t now, bool fresh, uint16_t mm) {
    if (!active || confirmed) return;
    if (!fresh) { nearSince = 0; return; }             // no data: cannot confirm, does not reset "saw far"
    if (mm > WAKE_NEAR_MM) {
      nearSince = 0;
      if (!farSince) farSince = now ? now : 1;
      if (now - farSince >= WAKE_NEED_FAR_MS) sawFar = true;
    } else {
      farSince = 0;
      if (!sawFar) return;
      if (!nearSince) nearSince = now ? now : 1;
      if (now - nearSince >= WAKE_HOLD_MS) confirmed = true;
    }
  }
};

// Quiet hours with wrap-around (22 -> 7).
inline bool inQuietHours(int hour, int startH, int endH) {
  if (startH == endH) return false;
  return startH < endH ? (hour >= startH && hour < endH) : (hour >= startH || hour < endH);
}

// May the robot speak a greeting now?
inline bool greetAllowed(bool timeValid, int hour, bool everGreeted, uint32_t now, uint32_t lastGreet, uint32_t cooldownMs) {
  if (!timeValid) return false;                        // no clock = cannot know if it is night
  if (inQuietHours(hour, GREET_QUIET_START_H, GREET_QUIET_END_H)) return false;
  if (everGreeted && (uint32_t)(now - lastGreet) < cooldownMs) return false;
  return true;
}

}  // namespace proxlogic
