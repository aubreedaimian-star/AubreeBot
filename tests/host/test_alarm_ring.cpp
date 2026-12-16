// Integration test of the real alarm state machine (alarm.cpp built WITHOUT HOST_TEST, linked with the
// real settings / switchbot / environment modules against the host shims).
#include <Arduino.h>
#include "config.h"
#include "alarm.h"
#include "settings.h"
void host_advance(uint32_t ms);
// Snoozes use monotonic millis() independently of clock sync.
static int g_pass = 0, g_fail = 0;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main() {
  settings::begin();
  host_advance(5000);
  using namespace alarm_clock;
  // alarmtest must reach the robot as a RING event (bug found on hardware 2026-12-11)
  startTest();
  CHECK(ringing());
  CHECK(update() == RING);
  CHECK(update() == NONE);           // announced once only
  CHECK(ringing());
  // tap = snooze: ring stops, then comes back
  snoozeSeconds(20);
  CHECK(!ringing());
  host_advance(10000);
  CHECK(update() == NONE);
  host_advance(11000);
  CHECK(update() == RING);
  CHECK(ringing());
  // long press = stop
  stopRinging();
  CHECK(!ringing());
  host_advance(2000);
  CHECK(update() == NONE);
  // test alarm stopped before the robot saw it must not ring
  startTest();
  stopRinging();
  CHECK(update() == NONE);
  // nobody stops it: gives up after 10 minutes
  startTest();
  CHECK(update() == RING);
  host_advance(ALARM_RING_MAX_MS + 10);
  CHECK(update() == RING_TIMEOUT);
  CHECK(!ringing());
  // snooze limit: two snoozes, the third tap is refused and the alarm keeps ringing
  startTest();
  CHECK(update() == RING);
  CHECK(snoozeCount() == 0 && snoozesLeft() == ALARM_MAX_SNOOZES);
  CHECK(snooze(1));
  CHECK(snoozeCount() == 1 && !ringing());
  host_advance(61000);
  CHECK(update() == RING);
  CHECK(snoozeCount() == 1);                  // re-ring after a snooze keeps the count (louder line)
  CHECK(snooze(1));
  host_advance(61000);
  CHECK(update() == RING);
  CHECK(snoozesLeft() == 0);
  CHECK(!snooze(1));                          // refused
  CHECK(ringing());                           // still ringing
  CHECK(update() == NONE);
  stopRinging();
  CHECK(snoozeCount() == 0);                  // next alarm starts fresh
  // demo: tap-snooze then shorten it must count once, not twice
  startTest();
  update();
  CHECK(snooze(5));
  CHECK(snoozeSeconds(20));
  CHECK(snoozeCount() == 1);
  stopRinging();
  settings::get().catchMe=true;
  startTest();
  CHECK(update()==RING && locked());
  cancel();
  stopRinging();
  CHECK(ringing() && locked());
  CHECK(!snoozeSeconds(2));
  CHECK(snooze(1));
  startTest();
  cancel();
  stopRinging();
  CHECK(!ringing() && locked() && snoozed() && snoozeCount()==1);
  host_advance(299000);
  CHECK(update()==NONE);
  host_advance(1000);
  CHECK(update()==RING);
  CHECK(snooze(30));
  host_advance(300000);
  CHECK(update()==RING);
  CHECK(!snooze(1) && locked());
  finish();
  CHECK(!locked() && !ringing() && !snoozed());
  printf("alarm ring tests: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
