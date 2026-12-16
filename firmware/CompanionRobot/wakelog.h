#pragma once
// Wake-up log: the last 7 mornings, kept in NVS. "How long did it take to get Aubree out of bed?"
// Recorded from the alarm itself (first ring -> long press "I'm up"), so it is real data,
// not a guess. Room temperature at ring and at get-up shows whether the preheat worked.
#include <Arduino.h>

namespace wakelog {

struct Morning {
  uint32_t ringEpoch;     // 0 = empty slot
  uint16_t minutesToUp;   // 0xFFFF = never got up (alarm timed out)
  uint8_t snoozes;
  uint8_t preheated;      // 1 if a preheat press happened before this ring
  int16_t tempRingX10;    // room temperature x10 at the first ring, INT16_MIN unknown
  int16_t tempUpX10;
  uint32_t scheduled, firstTouch, confirmed, requested;
  int16_t humidityX10;
  char method[16], result[80];      // at get-up
};

static const int DAYS = 7;

void begin();
void ringStarted(uint32_t epoch, float tempC, bool preheated);   // first ring of a session only
void gotUp(uint32_t epoch, uint8_t snoozes, float tempC, const char* method="hold");        // long press during the alarm
void gaveUp(const char* method="timeout");
void touchAt(uint32_t epoch);
void noteSnooze(uint8_t n);
void details(uint32_t scheduled, float humidity, uint32_t requested, const char* result);
void verdict(uint32_t press, const char* result);                                                   // alarm timed out
int count();
Morning get(int i);                                              // 0 = most recent
bool sessionOpen();

// pure helpers (host-tested)
uint16_t minutesBetween(uint32_t a, uint32_t b);
int16_t toX10(float t);

}  // namespace wakelog
