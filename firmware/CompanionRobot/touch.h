#pragma once
// HW-139 touch: debounced, one event per gesture.
//   TAP        released before TOUCH_LONG_MS
//   MULTI_TAP  the TOUCH_MULTI_COUNT-th tap inside TOUCH_MULTI_WINDOW_MS (replaces that TAP)
//   LONG_PRESS fired once while still held at TOUCH_LONG_MS; the release that follows is swallowed
#include <Arduino.h>

namespace touch {
enum Event { NONE, TAP, MULTI_TAP, LONG_PRESS };
void resetGesture();
void begin();
Event update(uint32_t now);     // call every loop; returns at most one event
bool pressed();                 // debounced state
bool rawLevel();                // electrical level of GPIO6
uint32_t eventCount();
const char* name(Event e);
}
