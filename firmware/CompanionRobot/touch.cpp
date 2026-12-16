#include "touch.h"
#include "config.h"
#include "pins.h"
#ifndef HOST_TEST
#include "alarm.h"
#endif

namespace touch {

static bool g_raw = false, g_state = false, g_longFired = false;
static uint32_t g_changedAt = 0, g_pressAt = 0, g_firstTapAt = 0;
static int g_taps = 0;
static uint32_t g_events = 0;

static bool readActive() {
  bool level = digitalRead(PIN_TOUCH) == HIGH;
  return TOUCH_ACTIVE_HIGH ? level : !level;
}

void begin() {
  pinMode(PIN_TOUCH, INPUT);    // HW-139 has a push-pull output, no pull needed
  g_raw = g_state = readActive();
  g_longFired = g_state;        // a finger already on the pad at boot must not trigger anything
  g_changedAt = millis();
}

void resetGesture() {
  g_taps=0;
  g_longFired=g_state || g_raw;
}

Event update(uint32_t now) {
  bool r = readActive();
  if (r != g_raw) {
    g_raw = r;
    g_changedAt = now;
  }
  if (g_raw != g_state && now - g_changedAt >= TOUCH_DEBOUNCE_MS) {
    g_state = g_raw;
    if (g_state) {                         // press
      g_pressAt = now;
      g_longFired = false;
    } else {                               // release
      if (g_longFired) {
        g_longFired = false;
        return NONE;                       // long press already handled
      }
      if (g_taps == 0 || now - g_firstTapAt > TOUCH_MULTI_WINDOW_MS) {
        g_taps = 0;
        g_firstTapAt = now;
      }
      g_taps++;
      g_events++;
      if (g_taps >= TOUCH_MULTI_COUNT) {
        g_taps = 0;
        return MULTI_TAP;
      }
      return TAP;
    }
  }
  uint32_t threshold = TOUCH_LONG_MS;
#ifndef HOST_TEST
  if (alarm_clock::ringing() && alarm_clock::locked()) threshold = 2000;
#endif
  if (g_raw && g_state && !g_longFired && now - g_pressAt >= threshold) {
    g_longFired = true;
    g_taps = 0;
    g_events++;
    return LONG_PRESS;
  }
  return NONE;
}

bool pressed() { return g_state; }
bool rawLevel() { return digitalRead(PIN_TOUCH) == HIGH; }
uint32_t eventCount() { return g_events; }

const char* name(Event e) {
  switch (e) {
    case TAP: return "TAP";
    case MULTI_TAP: return "MULTI_TAP";
    case LONG_PRESS: return "LONG_PRESS";
    default: return "NONE";
  }
}

}  // namespace touch
