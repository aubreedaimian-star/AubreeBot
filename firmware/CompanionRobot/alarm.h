#pragma once
// Daily alarm + winter-morning preheat.
// Works on absolute epochs computed with mktime(tm_isdst = -1) in the UK time zone, so midnight
// crossing (alarm 00:10, preheat 23:40) and BST changes are handled by the C library.
// Duplicate protection: the epoch of the occurrence that already rang / was preheated is stored
// in NVS, so a reboot neither rings again nor presses the heater twice.
#include <Arduino.h>
#include <time.h>

namespace alarm_clock {

enum Event { NONE, RING, RING_TIMEOUT, PREHEAT_PRESSED, PREHEAT_SKIPPED };

void begin();
Event update();                       // call from loop() (cheap, evaluates once per second)
void set(uint8_t hour, uint8_t minute);   // also enables
void cancel();                        // disable the daily alarm
void startTest();                     // ring now (does not touch the daily guards)
bool snooze(uint8_t minutes);         // stop ringing, ring again later; false = snooze limit reached (keeps ringing)
bool snoozeSeconds(uint16_t seconds); // demo only: shortened snooze (counts towards the limit)
bool locked();
void finish();
void stopRinging();                   // stop this occurrence, keeps the daily alarm
bool ringing();
bool isTest();                        // the current ring came from startTest() (not logged as a morning)
uint8_t snoozeCount();                // snoozes used for the current alarm (0 on a fresh ring)
uint8_t snoozesLeft();
bool snoozed();
time_t snoozeUntil();
time_t nextOccurrence();              // 0 if alarm off or time unknown
const char* lastPreheatNote();

// pure helpers (host tested)
time_t occurrenceFor(time_t now, int hour, int minute, int windowSec);
bool inPreheatWindow(time_t now, time_t occ, int leadMin);

}  // namespace alarm_clock
