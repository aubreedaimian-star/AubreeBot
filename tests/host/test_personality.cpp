// Personality & Behaviour engine: priority, context, cooldown, duration, follow-ups, random idle life, touch bursts,
// snooze mapping, real-environment watch and the praise detector. Pure logic, deterministic RNG.
#include <cstdio>
#include <cstdint>
#include <set>
#include <vector>
#include "personality_logic.h"
#include "sprite_player.h"
using namespace persona;
static int passed = 0, failed = 0;
#define CHECK(c) do { if (c) passed++; else { failed++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint32_t g_seq = 1;
static uint32_t lcg() { g_seq = g_seq * 1664525u + 1013904223u; return g_seq >> 8; }
static Engine mk() { Engine e; e.rng = lcg; return e; }

int main() {
  // ---- context rules
  { Engine e = mk();
    CHECK(e.request(F_GENTLE, 1000, C_IDLE).act == Out::SHOW);
    Engine b = mk();
    CHECK(b.request(F_GENTLE, 1000, C_BLOCKED).act == Out::NONE);         // voice / boot / manual face
    CHECK(b.request(F_GENTLE, 1000, C_HAPPY).act == Out::NONE);           // gentle only when idle
    CHECK(b.request(F_GENTLE, 1000, C_ALARM).act == Out::NONE);
    CHECK(b.request(F_ANNOYED, 1000, C_ALARM).act == Out::SHOW);          // annoyed is allowed to cover the ringing alarm
    Engine c = mk();
    CHECK(c.request(F_BASHFUL, 1000, C_ALARM).act == Out::NONE);          // a shy blush never covers the alarm
    CHECK(c.request(F_SAD, 1000, C_ERROR).act == Out::SHOW);              // a failure shows sad over the error state
    Engine d = mk();
    CHECK(d.request(F_MISCHIEVOUS, 1000, C_HAPPY).act == Out::SHOW);
    Engine f = mk();
    CHECK(f.request(F_CURIOUS, 1000, C_SLEEPING).act == Out::NONE);       // nobody looks around while asleep
    CHECK(f.request(F_CONTENT, 1000, C_SLEEPING).act == Out::NONE);
  }
  // ---- no cursed faces: reserved art has no persona face at all
  CHECK(faceFromName("low_battery") == F_NONE);
  CHECK(faceFromName("charging") == F_NONE);
  CHECK(faceFromName("sad") == F_SAD);

  // ---- priority: equal / lower never replaces, higher does
  { Engine e = mk();
    CHECK(e.request(F_MISCHIEVOUS, 1000, C_IDLE).act == Out::SHOW);       // prio 2
    CHECK(e.request(F_GENTLE, 1100, C_IDLE).act == Out::NONE);            // prio 1: refused
    CHECK(e.request(F_CONTENT, 1200, C_IDLE).act == Out::NONE);           // prio 2: equal, refused
    CHECK(e.request(F_BASHFUL, 1300, C_IDLE).act == Out::SHOW);           // prio 3: replaces
    CHECK(e.activeFace() == F_BASHFUL);
    CHECK(e.request(F_SAD, 1400, C_IDLE).act == Out::SHOW);               // prio 5 wins over everything
    CHECK(e.request(F_ANNOYED, 1500, C_IDLE).act == Out::NONE);
  }
  // ---- cooldown
  { Engine e = mk();
    CHECK(e.request(F_GENTLE, 1000, C_IDLE).act == Out::SHOW);
    e.cancel();
    CHECK(e.request(F_GENTLE, 5000, C_IDLE).act == Out::NONE);            // 20 s cooldown
    CHECK(e.request(F_GENTLE, 21001, C_IDLE).act == Out::SHOW);
    e.cancel();
    CHECK(e.request(F_GENTLE, 22000, C_IDLE, 0, 0, true).act == Out::SHOW); // force (hardware test) ignores cooldown
  }
  // ---- duration + auto restore (non-blocking: only tick() moves time)
  { Engine e = mk(); e.idleMinMs = 1000000; e.idleSpanMs = 0;
    CHECK(e.request(F_GENTLE, 1000, C_IDLE).act == Out::SHOW);
    CHECK(e.tick(2000, C_IDLE).act == Out::NONE);
    CHECK(e.tick(3499, C_IDLE).act == Out::NONE);
    Out o = e.tick(3500, C_IDLE);
    CHECK(o.act == Out::RESTORE);
    CHECK(!e.active());
    CHECK(e.tick(3600, C_IDLE).act == Out::NONE);
    // time wrap-around
    Engine w = mk(); w.idleMinMs = 1000000; w.idleSpanMs = 0;
    CHECK(w.request(F_GENTLE, 0xFFFFFF00u, C_IDLE).act == Out::SHOW);
    CHECK(w.tick(0xFFFFFF00u + 2499, C_IDLE).act == Out::NONE);
    CHECK(w.tick(0xFFFFFF00u + 2500, C_IDLE).act == Out::RESTORE);
  }
  // ---- someone else takes the display: overlay vanishes silently (no RESTORE over their face)
  { Engine e = mk();
    e.request(F_BASHFUL, 1000, C_HAPPY);
    CHECK(e.tick(1100, C_BLOCKED).act == Out::NONE);
    CHECK(!e.active());
  }
  // ---- disabled = old behaviour
  { Engine e = mk(); e.enabled = false;
    CHECK(e.request(F_SAD, 1000, C_IDLE).act == Out::NONE);
    CHECK(e.tick(100000, C_IDLE).act == Out::NONE);
  }
  { Engine e = mk();
    e.request(F_GENTLE, 1000, C_IDLE); e.enabled = false;
    CHECK(e.tick(1100, C_IDLE).act == Out::RESTORE);                      // switching it off mid-overlay hands the display back
  }
  // ---- follow-ups (gentle after wake / conversation end)
  { Engine e = mk(); e.idleMinMs = 1000000; e.idleSpanMs = 0;
    e.schedule(F_GENTLE, 2600);
    CHECK(e.tick(2000, C_HAPPY).act == Out::NONE);                        // not due yet
    Out o = e.tick(2700, C_IDLE);
    CHECK(o.act == Out::SHOW && o.face == F_GENTLE);
    Engine l = mk(); l.idleMinMs = 1000000; l.idleSpanMs = 0;
    l.schedule(F_GENTLE, 2600);
    CHECK(l.tick(9000, C_IDLE).act == Out::NONE);                         // 6 s late: dropped, not shown out of context
    Engine v = mk(); v.idleMinMs = 1000000; v.idleSpanMs = 0;
    v.schedule(F_GENTLE, 2600);
    CHECK(v.tick(2700, C_BLOCKED).act == Out::NONE);                      // a voice turn started: waits...
    CHECK(v.tick(2800, C_IDLE).act == Out::SHOW);                         // ...and still fires if inside the window
    Engine q = mk();
    int ok = 0; for (int i = 0; i < 6; i++) ok += q.schedule(F_GENTLE, 5000);
    CHECK(ok == 4);                                                       // bounded queue: never grows, never blocks
  }
  // ---- random idle life is not a metronome
  { Engine e = mk();
    std::vector<uint32_t> shows; int cnt[F_COUNT] = {0};
    for (uint32_t t = 0; t < 4UL * 3600000UL; t += 100) {                 // 4 h of idle, 100 ms loop
      Out o = e.tick(t, C_IDLE);
      if (o.act == Out::SHOW) { shows.push_back(t); cnt[o.face]++; }
    }
    CHECK(shows.size() > 150);
    std::set<uint32_t> gaps; bool minOk = true;
    for (size_t i = 1; i < shows.size(); i++) { uint32_t g = shows[i] - shows[i - 1]; gaps.insert(g / 1000); if (g < 25000) minOk = false; }
    CHECK(minOk);                                                         // never more often than every 25 s
    CHECK(gaps.size() > 20);                                              // many different gaps = no fixed period
    CHECK(cnt[F_GENTLE] > cnt[F_MISCHIEVOUS] * 3);                        // mischievous stays rare
    CHECK(cnt[F_MISCHIEVOUS] > 0 && cnt[F_CURIOUS] > 0 && cnt[F_GENTLE] > 0);
    CHECK(cnt[F_ANGRY] + cnt[F_ANNOYED] + cnt[F_SAD] + cnt[F_BASHFUL] + cnt[F_CONTENT] == 0);   // idle life never fakes an event face
  }
  { Engine e = mk(); e.idleMinMs = 1000; e.idleSpanMs = 0;
    e.tick(0, C_IDLE);
    Out o = e.tick(1500, C_HAPPY);                                        // due while she is being petted: nothing, and no burst later
    CHECK(o.act == Out::NONE);
    CHECK(e.tick(2000, C_IDLE).act == Out::NONE);
    CHECK(e.tick(9600, C_IDLE).act == Out::SHOW);
  }
  // ---- touch bursts
  { TouchBurst b;
    CHECK(b.tap(0) == F_NONE); CHECK(b.tap(1000) == F_NONE);
    CHECK(b.tap(2000) == F_MISCHIEVOUS);                                  // 3 touches in 5 s
    TouchBurst s;
    CHECK(s.tap(0) == F_NONE); CHECK(s.tap(10000) == F_NONE); CHECK(s.tap(20000) == F_NONE);   // slow taps: nothing
    TouchBurst c; Face last = F_NONE;
    for (int i = 0; i < 6; i++) last = c.tap(i * 3000);                   // 6 touches in 15 s = stroking
    CHECK(last == F_CONTENT);
    CHECK(c.tap(16000) == F_NONE);                                        // counter restarted
    TouchBurst m; for (int i = 0; i < 20; i++) m.tap(i * 100);            // ring buffer overflow must not crash
    CHECK(m.n <= 8);
  }
  // ---- snooze mapping (3rd press = the one the alarm refuses)
  CHECK(snoozeFace(1) == F_NONE);
  CHECK(snoozeFace(2) == F_ANGRY);
  CHECK(snoozeFace(3) == F_ANNOYED);
  CHECK(snoozeFace(9) == F_ANNOYED);
  // ---- real environment change -> curious
  { EnvWatch w; uint32_t t = 0;
    CHECK(!w.feed(true, 20.0f, 45, t));                                   // first reading = baseline
    CHECK(!w.feed(true, 21.0f, 45, t + 60000));                           // +1 C but inside the 3 min learning phase
    CHECK(!w.feed(false, 99.0f, 99, t + 200000));                         // invalid reading is ignored completely
    EnvWatch x; x.feed(true, 20.0f, 45, 0);
    CHECK(!x.feed(true, 20.2f, 46, 250000));                              // small drift: nothing
    CHECK(x.feed(true, 21.0f, 46, 260000));                               // +0.8 C after warm-up: valid change
    CHECK(!x.feed(true, 22.0f, 46, 300000));                              // inside the 5 min gap: only follows the room
    EnvWatch h; h.feed(true, 20.0f, 45, 0);
    CHECK(h.feed(true, 20.0f, 52, 300000));                               // humidity +7 %
  }
  // ---- praise / affection words (voice transcript, checked locally)
  CHECK(isAffection("I love you, robot"));
  CHECK(isAffection("Good robot!"));
  CHECK(isAffection("你好可爱"));
  CHECK(isAffection("谢谢你"));
  CHECK(isAffection("我爱你"));
  CHECK(!isAffection("what time is it"));
  CHECK(!isAffection("execute the plan"));                                // "cute" inside a word is not praise
  CHECK(!isAffection("今天天气怎么样"));
  CHECK(!isAffection(""));
  CHECK(!isAffection(nullptr));
  // ---- names
  CHECK(faceFromName("annoyed") == F_ANNOYED);
  CHECK(faceFromName("nope") == F_NONE);

  // ---- JITTER blink timeline (sprite_player): timing only, designed blink frames untouched
  { const uint16_t ms[6] = {1450, 850, 700, 65, 85, 100};
    spriteplayer::Jitter j; j.seed = 0xC0FFEEu;
    std::vector<uint32_t> cycleLens; uint32_t prevCycle = 0, cycStart = 0; int lastFrame = -1; bool orderOk = true;
    for (uint32_t t = 0; t < 600000; t += 5) {
      uint8_t f = spriteplayer::frameAtJitter(j, 6, ms, t);
      if (j.cycle != prevCycle) { cycleLens.push_back(j.cycleStart - cycStart); cycStart = j.cycleStart; prevCycle = j.cycle; if (lastFrame != 5) orderOk = false; lastFrame = -1; }
      if (f < lastFrame) orderOk = false;
      lastFrame = f;
    }
    CHECK(orderOk);                                                       // 0..5 in order every cycle
    std::set<uint32_t> distinct(cycleLens.begin(), cycleLens.end());
    CHECK(cycleLens.size() > 80);
    CHECK(distinct.size() > 60);                                          // lengths differ: not a fixed period
    uint32_t mn = ~0u, mx = 0; for (uint32_t l : cycleLens) { if (l < mn) mn = l; if (l > mx) mx = l; }
    CHECK(mn >= 1750 && mx <= 6900);                                      // 50..220 % of the 3000 ms open time + 250 ms blink
    // blink frames keep their designed duration exactly
    spriteplayer::Jitter k; k.seed = 77;
    for (uint32_t c = 0; c < 50; c++) { CHECK(spriteplayer::jitterDur(k, ms, 3, c) == 65 && spriteplayer::jitterDur(k, ms, 4, c) == 85 && spriteplayer::jitterDur(k, ms, 5, c) == 100); }
    // same seed -> same timeline (reproducible), different seed -> different
    spriteplayer::Jitter a, b, c2; a.seed = b.seed = 5; c2.seed = 6;
    bool same = true, diff = false;
    for (uint32_t t = 0; t < 60000; t += 7) {
      uint8_t fa = spriteplayer::frameAtJitter(a, 6, ms, t), fb = spriteplayer::frameAtJitter(b, 6, ms, t), fc = spriteplayer::frameAtJitter(c2, 6, ms, t);
      if (fa != fb) same = false;
      if (fa != fc) diff = true;
    }
    CHECK(same); CHECK(diff);
    // a stalled loop() (hours between two calls) must not hang
    spriteplayer::Jitter s; uint8_t f = spriteplayer::frameAtJitter(s, 6, ms, 7UL * 24 * 3600 * 1000); CHECK(f < 6);
    // restart (elapsed goes back) resets cleanly
    spriteplayer::Jitter r; spriteplayer::frameAtJitter(r, 6, ms, 50000); CHECK(spriteplayer::frameAtJitter(r, 6, ms, 10) == 0);
    CHECK(spriteplayer::frameAtJitter(r, 1, ms, 99999) == 0);
  }
  printf("personality: %d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
