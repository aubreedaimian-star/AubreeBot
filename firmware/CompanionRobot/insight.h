#pragma once
// Environment intelligence: turns raw SHT3X numbers into things the robot can act on.
//
//  * comfort + humidity classes (relative to the user's target temperature)
//  * temperature trend (degrees per hour, linear fit over the last 30 minutes)
//  * heater closed loop: the SwitchBot can only say "I pressed". After every press the robot
//    watches the room: a rise confirms the heater is really heating, no rise or a fall means it
//    probably is not (or the press switched it OFF). While heating it also notices when the
//    heater's own timer (2 h on the user's heater) runs out, from the temperature turning down.
//  * bond: a small Tamagotchi-style meter. Petting and talking raise it, being ignored lowers it.
//
// Everything here is inference from a single temperature sensor and is reported as such
// ("heating confirmed by +0.7 C"), never as a measured heater state.
#include <Arduino.h>

namespace insight {

enum Comfort { C_UNKNOWN, C_COLD, C_CHILLY, C_COMFY, C_WARM, C_HOT };
enum Humid { H_UNKNOWN, H_DRY, H_OK, H_DAMP };
enum HeatCheck { HC_NONE, HC_WATCHING, HC_CONFIRMED, HC_NO_RISE, HC_FELL, HC_NO_DATA };
enum Event { E_NONE, E_HEAT_CONFIRMED, E_HEAT_NO_RISE, E_HEAT_FELL, E_HEAT_ENDED, E_COMFORT_CHANGED };

struct Status {
  Comfort comfort;
  Humid humid;
  float trendPerHour;       // NAN if not enough history
  int comfortScore;         // 0..100, -1 unknown
  HeatCheck heat;
  float heatStartC;         // NAN if no watch
  float heatRiseC;          // max rise seen since the press
  uint32_t heatElapsedS;
  bool heatTimerEnded;      // heating was confirmed, then the room started cooling again
  int bond;                 // 0..100
};

void begin();
Event update(uint32_t now);           // call from loop(); returns at most one event per call
Status status();

// interaction hooks for the bond meter
void onPet(int amount);               // tap +6, multi-tap +12, conversation +5
// last 24 h, one point per 10 min, oldest first; returns the count
int dayHistory(int16_t* tX10, uint8_t* rh, int max);
const char* comfortName(Comfort c);
const char* humidName(Humid h);
const char* heatName(HeatCheck h);

// ---- pure helpers (host-tested) ----
Comfort comfortOf(float tempC, float target);
Humid humidOf(float rh);
int comfortScore(float tempC, float rh, float target);
// least-squares slope in C/hour over points younger than windowMin minutes (ageSec = seconds ago)
float trendPerHour(const float* temps, const uint32_t* ageSec, int n, int windowMin);
// heater verdict from the temperature at the press, now, the maximum since, and elapsed time
HeatCheck evaluateHeat(float startC, float nowC, float maxC, uint32_t elapsedMs);
// after a confirmed heat-up: has the room clearly turned down from its peak?
bool heatingEnded(float peakC, float nowC, uint32_t sinceConfirmMs);

}  // namespace insight
