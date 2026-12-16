#pragma once
// Dual N20 motor control with dead time, per-step and per-sequence time limits and an
// independent hardware-timer watchdog that forces all inputs LOW if the main loop stalls.
#include <Arduino.h>

namespace motor {

struct Step {
  int8_t a;      // motor A: -1 reverse, 0 off, +1 forward (electrical direction, before inversion)
  int8_t b;      // motor B
  uint16_t ms;
};

void begin();
void update(uint32_t now);                     // call from loop()
void play(const Step* steps, int n, const char* name);
void run(int a, int b, uint32_t ms, const char* name);   // single step, clamped to MOTOR_MAX_RUN_MS
void stop(const char* why = "stop");           // safe from any task
bool busy();
bool drivingForward();                         // a deliberate "forward" drive is running (not a sway or a shake)
const char* currentName();
void setInvert(bool a, bool b);                // runtime + persisted by caller
void printPins(Print& p);                      // commanded vs. measured GPIO levels
const char* lastStopReason();
uint32_t watchdogTrips();

// predefined motions
enum Motion { FORWARD, BACKWARD, TURN_LEFT, TURN_RIGHT, WIGGLE, HAPPY_SWAY, EXCITED, ALARM_SHAKE, SHIVER, NOD };
void motion(Motion m);
const char* motionName(Motion m);

}  // namespace motor
