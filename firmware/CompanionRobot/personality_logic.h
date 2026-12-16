#pragma once
// Personality & Behaviour engine - PURE logic (no Arduino, no display, no hardware), so it is unit-tested on the PC.
//
// It never draws anything. robot_state tells it about REAL events (a touch, a snooze, a finished conversation, a real
// failure ...) and the current context; the engine answers "show this face for this long" or "give the display back".
// The faces are the delivered bitmap art; this module only decides WHEN, never HOW a face looks.
//
// Rules that keep different events from fighting:
//   * priority      a running overlay is only replaced by a HIGHER priority one (equal or lower is refused)
//   * context       each face is allowed only in some robot states (a cute face never covers a voice turn or the alarm)
//   * cooldown      the same face cannot come back until its cooldown has passed
//   * duration      every overlay ends by itself (non-blocking: tick() is called from loop())
//   * blocked       while someone else owns the display (voice, boot, manual web face, heater verdict ...) nothing starts
//   * enabled       one switch turns the whole behaviour layer off; the robot then behaves exactly as before
#include <stdint.h>
#include <string.h>

namespace persona {

enum Face : uint8_t { F_NONE = 0, F_GENTLE, F_MISCHIEVOUS, F_ANNOYED, F_BASHFUL, F_CURIOUS, F_CONTENT, F_ANGRY, F_SAD, F_COUNT };

// What the robot is doing right now, reduced to what the personality needs to know.
enum Ctx : uint8_t { C_BLOCKED = 0, C_IDLE, C_HAPPY, C_SLEEPING, C_ALARM, C_ERROR };
static inline uint8_t ctxBit(Ctx c) { return (uint8_t)(1u << c); }

struct Rule {
  uint16_t ms;            // default duration
  uint32_t cooldownMs;    // minimum gap between two showings of this face
  uint8_t prio;           // default priority (events may pass their own)
};   // where a face may appear: see allowedMask()

// face:             ms    cooldown  prio
static const Rule RULES[F_COUNT] = {
    {0, 0, 0},                                                                        // F_NONE
    {2500, 20000, 1},                                                                 // F_GENTLE      (set below)
    {2200, 60000, 2},                                                                 // F_MISCHIEVOUS
    {2500, 15000, 4},                                                                 // F_ANNOYED
    {2500, 20000, 3},                                                                 // F_BASHFUL
    {1600, 12000, 3},                                                                 // F_CURIOUS     (one look-around = 1580 ms)
    {3000, 25000, 2},                                                                 // F_CONTENT
    {2200, 30000, 4},                                                                 // F_ANGRY
    {3500, 8000, 5},                                                                  // F_SAD
};
// allowed contexts are kept in a separate function so the table above stays readable
inline uint8_t allowedMask(Face f) {
  switch (f) {
    case F_GENTLE: return ctxBit(C_IDLE);
    case F_MISCHIEVOUS: return ctxBit(C_IDLE) | ctxBit(C_HAPPY);
    case F_ANNOYED: return ctxBit(C_IDLE) | ctxBit(C_ALARM) | ctxBit(C_SLEEPING);
    case F_BASHFUL: return ctxBit(C_IDLE) | ctxBit(C_HAPPY);
    case F_CURIOUS: return ctxBit(C_IDLE);
    case F_CONTENT: return ctxBit(C_IDLE) | ctxBit(C_HAPPY);
    case F_ANGRY: return ctxBit(C_IDLE) | ctxBit(C_ALARM) | ctxBit(C_SLEEPING);
    case F_SAD: return ctxBit(C_IDLE) | ctxBit(C_HAPPY) | ctxBit(C_ERROR);
    default: return 0;
  }
}
inline const char* faceName(Face f) {
  static const char* n[F_COUNT] = {"none", "gentle", "mischievous", "annoyed", "bashful", "curious", "content", "angry", "sad"};
  return f < F_COUNT ? n[f] : "?";
}
inline Face faceFromName(const char* s) {
  for (uint8_t i = 1; i < F_COUNT; i++) if (!strcmp(s, faceName((Face)i))) return (Face)i;
  return F_NONE;
}

inline bool timeReached(uint32_t now, uint32_t at) { return (int32_t)(now - at) >= 0; }

// ----------------------------------------------------------------------------- the engine
struct Out {
  enum Act : uint8_t { NONE, SHOW, RESTORE } act = NONE;   // SHOW: put `face` on the OLED. RESTORE: show the robot state's own face again
  Face face = F_NONE;
  uint16_t ms = 0;
};

class Engine {
 public:
  uint32_t (*rng)() = nullptr;          // injected: esp_random() on the robot, a fixed sequence in tests
  bool enabled = true;

  // random idle behaviour
  uint32_t idleMinMs = 25000, idleSpanMs = 40000;   // next idle action after 25..65 s, never a fixed period

  // ---- queries
  bool active() const { return ov_.face != F_NONE; }
  Face activeFace() const { return ov_.face; }
  uint8_t activePrio() const { return ov_.prio; }

  // ---- requests (events). Return SHOW when the face was accepted.
  Out request(Face f, uint32_t now, Ctx c, uint8_t prio = 0, uint16_t ms = 0, bool force = false) {
    Out o;
    if (!enabled || f == F_NONE || f >= F_COUNT) return o;
    if (c == C_BLOCKED) return o;
    if (!(allowedMask(f) & ctxBit(c))) return o;
    const Rule& r = RULES[f];
    if (!prio) prio = r.prio;
    if (!ms) ms = r.ms;
    if (!force && shown_[f] && (uint32_t)(now - lastAt_[f]) < r.cooldownMs) return o;     // cooldown
    if (ov_.face != F_NONE) {
      if (prio <= ov_.prio) return o;                                                      // equal or lower priority never replaces
    }
    ov_.face = f; ov_.prio = prio; ov_.until = now + ms;
    lastAt_[f] = now; shown_[f] = true;
    o.act = Out::SHOW; o.face = f; o.ms = ms;
    return o;
  }

  // The display is owned by someone else now (state change, manual face, heater verdict): drop the overlay WITHOUT restoring.
  void cancel() { ov_ = Overlay(); }

  // A follow-up that should appear after the current moment ends (e.g. gentle after the wake-up happy face).
  // Fires only if the context still allows it when the time comes; late ones (> lateMs) are dropped.
  bool schedule(Face f, uint32_t at, uint8_t prio = 0, uint16_t ms = 0, uint32_t lateMs = 4000) {
    for (auto& p : pend_) if (p.face == F_NONE) { p = Pending{f, at, prio, ms, lateMs}; return true; }
    return false;                                                  // queue full: drop (never block the robot)
  }

  // Call from loop(). Returns SHOW / RESTORE / NONE (at most one action per call).
  Out tick(uint32_t now, Ctx c) {
    Out o;
    if (!enabled) { if (ov_.face != F_NONE) { cancel(); o.act = Out::RESTORE; } clearPending(); return o; }
    if (c == C_BLOCKED) {                                          // someone else owns the display: drop the overlay, keep follow-ups that are still on time
      cancel();
      for (auto& p : pend_) if (p.face != F_NONE && (int32_t)(now - p.at) > (int32_t)p.lateMs) p = Pending();
      return o;
    }
    if (ov_.face != F_NONE && timeReached(now, ov_.until)) {       // finished by itself -> hand the display back
      cancel();
      o.act = Out::RESTORE;
      return o;
    }
    for (auto& p : pend_) {
      if (p.face == F_NONE || !timeReached(now, p.at)) continue;
      Pending q = p; p = Pending();
      if ((uint32_t)(now - q.at) > q.lateMs) continue;
      Out r = request(q.face, now, c, q.prio, q.ms);
      if (r.act == Out::SHOW) return r;
    }
    if (ov_.face == F_NONE) {                                      // random idle life: blink is the clip's own job, this adds glances and smiles
      if (nextIdle_ == 0) nextIdle_ = now + idleDelay();
      if (timeReached(now, nextIdle_)) {
        if (c != C_IDLE) { nextIdle_ = now + 8000; return o; }     // not idle: try again soon, no burst when idle returns
        nextIdle_ = now + idleDelay();
        uint32_t r = next() % 100;
        Face f = r < 50 ? F_GENTLE : r < 90 ? F_CURIOUS : F_MISCHIEVOUS;   // mischievous stays rare (10 %)
        return request(f, now, c, 1);                              // prio 1: any real event outranks it
      }
    }
    return o;
  }

  uint32_t nextIdleAt() const { return nextIdle_; }
  void resetIdleTimer() { nextIdle_ = 0; }
  void clearPending() { for (auto& p : pend_) p = Pending(); }

 private:
  struct Overlay { Face face = F_NONE; uint8_t prio = 0; uint32_t until = 0; };
  struct Pending { Face face = F_NONE; uint32_t at = 0; uint8_t prio = 0; uint16_t ms = 0; uint32_t lateMs = 0; };
  Overlay ov_;
  Pending pend_[4];
  uint32_t lastAt_[F_COUNT] = {0};
  bool shown_[F_COUNT] = {false};
  uint32_t nextIdle_ = 0;
  uint32_t next() { return rng ? rng() : 12345u; }
  uint32_t idleDelay() { return idleMinMs + (idleSpanMs ? next() % idleSpanMs : 0); }
};

// ----------------------------------------------------------------------------- touch bursts
// Mischievous: 3 touches within 5 s. Content: sustained stroking = 6 touches within 20 s.
struct TouchBurst {
  uint32_t t[8] = {0};
  uint8_t n = 0;
  void clear() { n = 0; }
  // returns F_CONTENT / F_MISCHIEVOUS / F_NONE
  Face tap(uint32_t now) {
    if (n == 8) { memmove(t, t + 1, 7 * sizeof(uint32_t)); n = 7; }
    t[n++] = now;
    if (count(now, 20000) >= 6) { clear(); return F_CONTENT; }
    if (count(now, 5000) >= 3) return F_MISCHIEVOUS;     // keep counting: more touches may still turn into stroking
    return F_NONE;
  }
  uint8_t count(uint32_t now, uint32_t window) const {
    uint8_t k = 0;
    for (uint8_t i = 0; i < n; i++) if ((uint32_t)(now - t[i]) <= window) k++;
    return k;
  }
};

// ----------------------------------------------------------------------------- alarm: snooze presses -> face
// Presses are counted by the personality itself (per alarm episode), because the alarm refuses a 3rd snooze.
// 2nd press: playful anger. 3rd (and later) press: annoyed.
inline Face snoozeFace(uint8_t pressNo) { return pressNo >= 3 ? F_ANNOYED : pressNo == 2 ? F_ANGRY : F_NONE; }

// ----------------------------------------------------------------------------- real environment change -> "curious"
// Uses only real readings. A slow baseline follows the room; a jump away from it (temperature or humidity) counts as
// a valid change. Invalid readings are ignored; nothing is ever invented.
struct EnvWatch {
  float tBase = 0, hBase = 0;
  bool have = false;
  uint32_t since = 0, lastFire = 0;
  float tStep = 0.6f, hStep = 6.0f;                    // deg C / % RH away from the baseline
  uint32_t warmupMs = 180000, minGapMs = 300000;       // 3 min to learn the room, then at most one per 5 min
  bool feed(bool valid, float tempC, float hum, uint32_t now) {
    if (!valid) return false;
    if (!have) { tBase = tempC; hBase = hum; have = true; since = now; return false; }
    bool hit = (tempC - tBase >= tStep || tBase - tempC >= tStep || hum - hBase >= hStep || hBase - hum >= hStep);
    if (hit && (uint32_t)(now - since) >= warmupMs && (!lastFire || (uint32_t)(now - lastFire) >= minGapMs)) {
      lastFire = now; tBase = tempC; hBase = hum; return true;
    }
    if (hit) { tBase = tempC; hBase = hum; }          // too early / too soon: just follow the room
    else { tBase += (tempC - tBase) * 0.02f; hBase += (hum - hBase) * 0.02f; }
    return false;
  }
};

// ----------------------------------------------------------------------------- praise / affection words (voice transcript)
// Local keyword check of what the owner just said; the text is neither stored nor sent anywhere.
inline bool containsNoCase(const char* hay, const char* needle) {
  size_t n = strlen(needle);
  if (!n) return false;
  bool asciiWord = (needle[0] >= 'a' && needle[0] <= 'z') || (needle[0] >= 'A' && needle[0] <= 'Z');
  for (const char* start = hay; *hay; hay++) {
    if (asciiWord && hay > start) {                    // "cute" must not match inside "execute"
      char p = hay[-1];
      if ((p >= 'a' && p <= 'z') || (p >= 'A' && p <= 'Z')) continue;
    }
    size_t i = 0;
    while (i < n && hay[i]) {
      char a = hay[i], b = needle[i];
      if (a >= 'A' && a <= 'Z') a += 32;
      if (b >= 'A' && b <= 'Z') b += 32;
      if (a != b) break;
      i++;
    }
    if (i == n) return true;
  }
  return false;
}
inline bool isAffection(const char* text) {
  static const char* const kw[] = {"喜欢你", "爱你", "好可爱", "真可爱", "可爱", "好棒", "真棒", "你最棒", "乖", "宝贝", "么么", "抱抱", "谢谢你",
                                   "love you", "i like you", "cute", "adorable", "good robot", "good boy", "good girl", "well done",
                                   "you're the best", "you are the best", "thank you", "so sweet"};
  if (!text || !*text) return false;
  for (const char* k : kw) if (containsNoCase(text, k)) return true;
  return false;
}

}  // namespace persona
