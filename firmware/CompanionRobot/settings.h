#pragma once
// Persistent user settings (Preferences / NVS, namespace "companion").
// Writes happen only when a value changes, never in a periodic loop.
#include <Arduino.h>

struct Settings {
  // audio
  uint8_t volume;
  // motors
  bool invertA;
  bool invertB;
  // alarm
  bool alarmOn;
  bool catchMe, calibrated;
  float offsetC;
  uint8_t alarmHour;
  uint8_t alarmMin;
  uint8_t snoozeMin;
  // heating
  bool autoHeat;            // automatic preheat before the alarm (default OFF)
  bool heatControl;         // master switch for ANY SwitchBot press (manual, voice, auto)
  float targetTemp;
  uint16_t preheatMin;
  // proximity (VL53L0X)
  bool greetOn;             // greet someone who walks up (never at night)
  bool wakeConfirm;         // alarm stops only after somebody walks up to the robot (default OFF)
  // SwitchBot
  char botMac[18];
  // guards that must survive a reboot
  int64_t lastAlarmFired;   // epoch of the alarm occurrence that already rang
  uint32_t requestedAt;
  char preNote[80];
  int64_t lastPreheatFor;   // epoch of the alarm occurrence whose preheat was already handled
};

namespace settings {
void begin();                 // load (+ one-time migration from legacy namespaces)
Settings& get();
void save();                  // writes only keys whose value changed
void printTo(Print& p);
const char* migrationNote();  // what the legacy migration found (for diagnostics)
}
