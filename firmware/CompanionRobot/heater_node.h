#pragma once
// Client for the heater node (second ESP32-S3: servo presses the timer's BOOST button, DHT22 watches the radiator).
// All network work runs in a worker task; callers only queue a request and read a snapshot.
//
// Honesty rules (same as the BLE Bot): an HTTP 202 means "the node accepted the request", NOT "the heater is on".
// The only evidence of heating is the radiator temperature rise the node reports (verdict "confirmed").
// Never retried automatically: a repeated press changes the timer's duration.
#include <Arduino.h>
#include "node_logic.h"

namespace node {

void begin();
bool configured();                       // NODE_HOST set in secrets.h
bool requestPress(const char* source);   // queue one POST /press; false if one is already pending

struct Status {
  bool configured;
  bool reachable;                        // a good /status answer within NODE_STALE_MS
  uint32_t ageMs;                        // age of the last good answer (0xFFFFFFFF = never)
  bool pressPending;                     // a press request is queued or in flight
  int lastPressHttp;                     // 0 none yet, 202 accepted, 409 refused by the node, -1 network error
  uint32_t lastAcceptedMs;               // millis() when the node accepted a press (0 = never)
  char detail[64];
  nodelogic::Snap snap;
};

Status status();
bool requestMode(const char* mode);
String extraJson(const Status& n);
uint32_t lastAcceptedMs();
void printTo(Print& p);

}  // namespace node
