#include "personality.h"
#include "display.h"
#include "environment.h"
#include "eventlog.h"
#include "config.h"

namespace personality {

using namespace persona;

static Engine g_eng;
static TouchBurst g_touch;
static EnvWatch g_env;
static uint8_t g_snoozePress = 0;
static uint32_t g_envAt = 0;
static uint32_t g_shown = 0, g_refused = 0;

static uint32_t rnd() { return esp_random(); }

static display::Expr exprFor(Face f) {
  switch (f) {
    case F_GENTLE: return display::GENTLE;
    case F_MISCHIEVOUS: return display::MISCHIEVOUS;
    case F_ANNOYED: return display::ANNOYED;
    case F_BASHFUL: return display::BASHFUL;
    case F_CURIOUS: return display::CURIOUS;
    case F_CONTENT: return display::CONTENT;
    case F_ANGRY: return display::ANGRY;
    case F_SAD: return display::SAD;
    default: return display::IDLE;
  }
}

static bool apply(const Out& o, const char* caption = nullptr) {
  if (o.act != Out::SHOW) { g_refused++; return false; }
  display::Expr e = exprFor(o.face);
  if (display::reserved(e)) return false;                 // can never happen (no such Face), kept as a hard stop
  display::setExpr(e);
  if (caption && *caption) display::caption(caption, o.ms);
  g_shown++;
  LOGI("PERSONA", "%s for %u ms", faceName(o.face), (unsigned)o.ms);
  return true;
}

void begin() {
  g_eng.rng = rnd;
  g_eng.enabled = true;
  g_eng.resetIdleTimer();
}
void setEnabled(bool on) { g_eng.enabled = on; if (!on) g_eng.clearPending(); }
bool enabled() { return g_eng.enabled; }
bool active() { return g_eng.active(); }
void setIdleLife(bool on) { g_eng.idleMinMs = on ? 25000 : 0x7FFFFFFFu; g_eng.idleSpanMs = on ? 40000 : 0; g_eng.resetIdleTimer(); }
void cancel() { g_eng.cancel(); }

void event(Event e, Ctx c, uint32_t now, const char* text, uint32_t value) {
  if (!g_eng.enabled) return;
  switch (e) {
    case EV_WAKE: g_eng.schedule(F_GENTLE, now + (value ? value : 2500) + 100); break;
    case EV_CONVO_END:
      if (isAffection(text)) apply(g_eng.request(F_BASHFUL, now, c));
      else g_eng.schedule(F_GENTLE, now + 1600);
      break;
    case EV_TAP: {
      Face f = g_touch.tap(now);
      if (f != F_NONE) apply(g_eng.request(f, now, c));
      break;
    }
    case EV_SNOOZE: {
      if (g_snoozePress < 250) g_snoozePress++;
      Face f = snoozeFace(g_snoozePress);
      if (f != F_NONE) apply(g_eng.request(f, now, c));
      break;
    }
    case EV_ALARM_RESET: g_snoozePress = 0; break;
    case EV_GOT_UP:
      g_snoozePress = 0;
      if (value <= 1) g_eng.schedule(F_CONTENT, now + 3100);       // got up with at most one snooze: proud and calm
      break;
    case EV_TASK_FAILED: apply(g_eng.request(F_SAD, now, c, 0, value ? (uint16_t)value : 0), text); break;
    case EV_TASK_OK: g_eng.schedule(F_CONTENT, now + value, 0, 0, 6000); break;
    case EV_COMMAND: apply(g_eng.request(F_CURIOUS, now, c)); break;
    case EV_PET_APP: apply(g_eng.request(F_BASHFUL, now, c)); break;
  }
}

bool update(uint32_t now, Ctx c) {
  // real environment change -> curious (readings are real; invalid ones are ignored)
  if (g_eng.enabled && now - g_envAt > 5000) {
    g_envAt = now;
    env::Reading r = env::read();
    if (g_env.feed(r.valid, r.tempC, r.humidity, now)) apply(g_eng.request(F_CURIOUS, now, c));
  }
  Out o = g_eng.tick(now, c);
  if (o.act == Out::SHOW) { apply(o); return false; }
  return o.act == Out::RESTORE;
}

bool fire(const char* name, Ctx c, uint32_t now, String& err) {
  Face f = faceFromName(name);
  if (f == F_NONE) { err = "unknown personality face (gentle, mischievous, annoyed, bashful, curious, content, angry, sad)"; return false; }
  g_eng.cancel();
  Out o = g_eng.request(f, now, c, 0, 0, true);
  if (o.act != Out::SHOW) { err = String("not allowed in the current robot state (") + (c == C_BLOCKED ? "busy" : "wrong context") + ")"; return false; }
  return apply(o, f == F_SAD ? "Test: task failed" : nullptr);
}

void printTo(Print& out, uint32_t now) {
  out.printf("[PERSONA] %s, overlay=%s, shown=%u refused=%u, next idle action in %ld s, snooze presses=%u\n",
             g_eng.enabled ? "ON" : "OFF", faceName(g_eng.activeFace()), (unsigned)g_shown, (unsigned)g_refused,
             g_eng.nextIdleAt() ? (long)((int32_t)(g_eng.nextIdleAt() - now) / 1000) : -1L, g_snoozePress);
}

}  // namespace personality
