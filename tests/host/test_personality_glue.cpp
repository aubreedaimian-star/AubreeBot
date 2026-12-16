// REAL personality.cpp + REAL display.cpp + REAL art tables: events go in, the face that reaches display::setExpr is checked.
#include "Arduino.h"
#include <cstdio>
#include <set>
#include <vector>
#include "display.h"
#include "personality.h"
#include "audio.h"
#include "environment.h"
#include "settings.h"
uint8_t g_page[1024];
int g_displayCalls = 0;
static bool g_valid = true; static float g_t = 21, g_h = 45;
namespace audio { uint16_t micLevelRms() { return 0; } uint8_t outputLevel() { return 0; } }
namespace env { Reading read() { Reading r{}; r.valid = g_valid; r.tempC = g_t; r.humidity = g_h; return r; } }
namespace settings { static Settings s; Settings& get() { return s; } }
static int passed = 0, failed = 0;
#define CHECK(c) do { if (c) passed++; else { failed++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace personality; using persona::C_IDLE; using persona::C_HAPPY; using persona::C_SLEEPING; using persona::C_ALARM; using persona::C_ERROR; using persona::C_BLOCKED;

int main() {
  display::begin(); begin();
  uint32_t t = 100000;
  // 3 touches in 5 s -> mischievous, ends by itself, display handed back
  display::setExpr(display::HAPPY);
  event(EV_TAP, C_HAPPY, t); event(EV_TAP, C_HAPPY, t + 800);
  CHECK(display::expr() == display::HAPPY);
  event(EV_TAP, C_HAPPY, t + 1600);
  CHECK(display::expr() == display::MISCHIEVOUS && active());
  CHECK(!update(t + 3000, C_HAPPY));
  CHECK(update(t + 3900, C_HAPPY));                       // 2200 ms later: restore requested
  display::setExpr(display::HAPPY);
  // snooze escalation inside one alarm episode
  t += 600000; event(EV_ALARM_RESET, C_ALARM, t);
  event(EV_SNOOZE, C_SLEEPING, t + 10);                   // 1st snooze: nothing special
  CHECK(!active());
  display::setExpr(display::SLEEPING);
  event(EV_SNOOZE, C_SLEEPING, t + 300000);               // 2nd: playful anger
  CHECK(display::expr() == display::ANGRY);
  update(t + 310000, C_SLEEPING); display::setExpr(display::ALARM);
  event(EV_SNOOZE, C_ALARM, t + 600000);                  // 3rd (refused by the alarm): annoyed over the ringing face
  CHECK(display::expr() == display::ANNOYED);
  CHECK(update(t + 603000, C_ALARM));
  event(EV_GOT_UP, C_HAPPY, t + 700000, nullptr, 2);      // got up after 2 snoozes: no content follow-up
  display::setExpr(display::HAPPY);
  CHECK(!update(t + 704000, C_IDLE) && display::expr() == display::HAPPY);
  // affection in the transcript -> bashful; plain talk -> gentle after the happy face
  t += 1000000; display::setExpr(display::HAPPY);
  event(EV_CONVO_END, C_HAPPY, t, "you are so cute");
  CHECK(display::expr() == display::BASHFUL);
  update(t + 3000, C_IDLE); display::setExpr(display::IDLE);
  t += 100000;
  event(EV_CONVO_END, C_HAPPY, t, "what is the weather");
  CHECK(display::expr() == display::IDLE);
  update(t + 1700, C_IDLE);
  CHECK(display::expr() == display::GENTLE);
  update(t + 5000, C_IDLE); display::setExpr(display::IDLE);
  // real task failure -> sad with its hint, even over the error state
  t += 100000; display::setExpr(display::ERROR);
  event(EV_TASK_FAILED, C_ERROR, t, "Can't reach my brain", 3000);
  CHECK(display::expr() == display::SAD);
  // new command / phone pet
  t += 100000; update(t, C_IDLE); display::setExpr(display::IDLE);        // the sad overlay has long ended
  event(EV_COMMAND, C_IDLE, t); CHECK(display::expr() == display::CURIOUS);
  update(t + 2000, C_IDLE); display::setExpr(display::HAPPY);
  event(EV_PET_APP, C_HAPPY, t + 5000); CHECK(display::expr() == display::BASHFUL);
  // blocked contexts: a voice turn / manual face is never interrupted
  display::setExpr(display::LISTENING);
  event(EV_COMMAND, C_BLOCKED, t + 900000); CHECK(display::expr() == display::LISTENING);
  // real environment change -> curious (only valid readings); after the learning phase
  t += 2000000; display::setExpr(display::IDLE); setIdleLife(false); update(t, C_IDLE);
  g_t = 21; for (int i = 0; i < 40; i++) update(t + i * 6000, C_IDLE);
  display::setExpr(display::IDLE);
  g_valid = false; g_t = 30; update(t + 400000, C_IDLE); CHECK(display::expr() == display::IDLE);   // invalid reading: ignored
  g_valid = true; g_t = 22.5f; update(t + 410000, C_IDLE); CHECK(display::expr() == display::CURIOUS);
  setIdleLife(true);
  // switch off = old behaviour
  setEnabled(false); display::setExpr(display::IDLE);
  event(EV_TASK_FAILED, C_IDLE, t + 900000, "x", 3000); CHECK(display::expr() == display::IDLE);
  setEnabled(true);
  // fire() for hardware tests respects the context
  String err; CHECK(!fire("low_battery", C_IDLE, t + 2000000, err)); CHECK(!fire("charging", C_IDLE, t + 2000000, err));
  CHECK(fire("gentle", C_IDLE, t + 2000000, err) && display::expr() == display::GENTLE);
  CHECK(!fire("gentle", C_BLOCKED, t + 2000100, err));
  // 6 hours of idle life: only allowed faces ever reach the display, reserved art never
  setEnabled(true); display::setExpr(display::IDLE); g_t = 22.5f;
  std::set<int> seen; bool bad = false;
  for (uint32_t k = 0; k < 6UL * 3600000UL; k += 100) {
    if (update(t + 3000000 + k, C_IDLE)) display::setExpr(display::IDLE);
    int e = display::expr(); seen.insert(e);
    if (e == display::LOW_BATTERY || e == display::CHARGING || e == display::ANGRY || e == display::ANNOYED || e == display::SAD || e == display::BASHFUL || e == display::CONTENT) bad = true;
  }
  CHECK(!bad);
  CHECK(seen.count(display::GENTLE) && seen.count(display::CURIOUS) && seen.count(display::MISCHIEVOUS) && seen.count(display::IDLE));
  // the idle clip really blinks at irregular intervals through the REAL display path, using only the 6 delivered frames
  { display::setExpr(display::HAPPY); display::setExpr(display::IDLE);
    uint32_t t0 = millis(); std::set<uint32_t> frames; std::vector<uint32_t> blinks; uint32_t last = 0; bool inBlink = false;
    for (uint32_t k = 0; k < 120000; k += 10) {
      display::update(t0 + k);
      uint32_t h = 2166136261u; for (int i = 0; i < 1024; i++) h = (h ^ g_page[i]) * 16777619u;
      frames.insert(h);
      // the blink starts when the (smallest) 'eyes shut' frame appears: detect by lit pixel count dropping a lot
      int lit = 0; for (int i = 0; i < 1024; i++) lit += __builtin_popcount(g_page[i]);
      bool shut = lit < 300;
      if (shut && !inBlink) { blinks.push_back(k - last); last = k; }
      inBlink = shut;
    }
    CHECK(frames.size() <= 6);                                         // only delivered frames ever reach the OLED
    std::set<uint32_t> gaps; for (size_t i = 1; i < blinks.size(); i++) gaps.insert(blinks[i] / 250);
    printf("blinks=%zu gaps=%zu\n", blinks.size(), gaps.size());
    CHECK(blinks.size() >= 15 && gaps.size() >= 6);                    // irregular
  }
  printf("personality glue: %d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
