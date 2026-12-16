// Host tests for the pure proximity logic.
#include <cstdio>
#include <stdint.h>
#include "proximity_logic.h"
using namespace proxlogic;
static int g_fail = 0, g_pass = 0;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

// feed `mm` every 50 ms for `ms`, return last event seen (any non-NONE)
static Event run(Tracker& t, uint32_t& now, uint16_t mm, uint32_t ms) {
  Event last = EV_NONE;
  for (uint32_t e = 0; e < ms; e += 50) { now += 50; Event ev = t.feed(now, true, mm); if (ev != EV_NONE) last = ev; }
  return last;
}
static void runWake(WakeGate& g, Tracker& t, uint32_t& now, uint16_t mm, uint32_t ms) {
  for (uint32_t e = 0; e < ms; e += 50) { now += 50; t.feed(now, true, mm); g.update(now, t.fresh(now), t.mm); }
}

int main() {
  CHECK(normalise(8190) == PROX_FAR_MM);
  CHECK(normalise(8191) == PROX_FAR_MM);
  CHECK(normalise(65535) == PROX_FAR_MM);
  CHECK(normalise(300) == 300);
  uint16_t a[5] = {500, 20, 510, 505, 9000}; CHECK(median5(a) == 505);

  // single spike does not create an arrival
  { Tracker t; uint32_t n = 1000; run(t, n, 1500, 2000);
    CHECK(!t.near); CHECK(run(t, n, 300, 50) == EV_NONE); run(t, n, 1500, 500); CHECK(!t.near); }
  // arrival needs ~0.8 s, departure ~3 s
  { Tracker t; uint32_t n = 1000; run(t, n, 1500, 1000);
    Event ev = run(t, n, 400, 1500); CHECK(ev == EV_ARRIVED); CHECK(t.near);
    CHECK(run(t, n, 1500, 1500) == EV_NONE); CHECK(t.near);               // still counted as present
    CHECK(run(t, n, 1500, 3500) == EV_LEFT); CHECK(!t.near); }
  // hysteresis: hovering at 650 mm keeps "near"
  { Tracker t; uint32_t n = 1000; run(t, n, 400, 2000); CHECK(t.near); run(t, n, 650, 5000); CHECK(t.near); }

  // obstacle: needs 2 consecutive near readings, and fresh data
  { Tracker t; uint32_t n = 1000; run(t, n, 800, 500);
    CHECK(!t.obstacle(n)); t.feed(n += 50, true, 90); CHECK(!t.obstacle(n));
    t.feed(n += 50, true, 90); CHECK(t.obstacle(n));
    t.feed(n += 50, true, 400); CHECK(!t.obstacle(n));
    t.feed(n += 50, true, 90); t.feed(n += 50, true, 90); CHECK(t.obstacle(n));
    CHECK(!t.obstacle(n + PROX_STALE_MS + 10));                           // stale = not trusted as an obstacle
  }
  // invalid reads never become distances
  { Tracker t; CHECK(t.feed(100, false, 0) == EV_NONE); CHECK(!t.haveSample); CHECK(!t.fresh(100)); }

  // wake gate: empty scene first, then somebody comes near and stays
  { Tracker t; WakeGate g; uint32_t n = 1000; g.begin();
    runWake(g, t, n, 1500, 3000); CHECK(g.sawFar); CHECK(!g.confirmed);
    runWake(g, t, n, 500, 2000); CHECK(!g.confirmed);
    runWake(g, t, n, 500, 1500); CHECK(g.confirmed); }
  // something always near (wall / already there) never confirms
  { Tracker t; WakeGate g; uint32_t n = 1000; g.begin(); runWake(g, t, n, 300, 20000); CHECK(!g.sawFar); CHECK(!g.confirmed); }
  // walking past (near < hold time) does not confirm
  { Tracker t; WakeGate g; uint32_t n = 1000; g.begin();
    runWake(g, t, n, 1500, 3000); runWake(g, t, n, 500, 1000); runWake(g, t, n, 1500, 500); runWake(g, t, n, 500, 1000);
    CHECK(!g.confirmed); }
  // inactive gate never confirms
  { Tracker t; WakeGate g; uint32_t n = 1000; runWake(g, t, n, 1500, 3000); runWake(g, t, n, 500, 5000); CHECK(!g.confirmed); }
  // sensor goes silent: cannot confirm
  { WakeGate g; g.begin(); for (uint32_t n = 1000; n < 30000; n += 50) g.update(n, false, 400); CHECK(!g.confirmed); }

  // quiet hours / greeting
  CHECK(inQuietHours(23, 22, 7)); CHECK(inQuietHours(3, 22, 7)); CHECK(!inQuietHours(7, 22, 7)); CHECK(!inQuietHours(12, 22, 7));
  CHECK(greetAllowed(true, 12, false, 1000, 0, GREET_COOLDOWN_MS));
  CHECK(!greetAllowed(false, 12, false, 1000, 0, GREET_COOLDOWN_MS));       // no clock
  CHECK(!greetAllowed(true, 23, false, 1000, 0, GREET_COOLDOWN_MS));        // night
  CHECK(!greetAllowed(true, 12, true, 1000 + 60000, 1000, GREET_COOLDOWN_MS)); // cooldown
  CHECK(greetAllowed(true, 12, true, 1000 + GREET_COOLDOWN_MS + 1, 1000, GREET_COOLDOWN_MS));

  printf("proximity logic: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
