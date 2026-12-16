#include "alarm.h"
#include "config.h"

namespace alarm_clock {

// occurrence of hh:mm that is either still to come, or started less than windowSec ago
time_t occurrenceFor(time_t now, int hour, int minute, int windowSec) {
  struct tm tmv;
  localtime_r(&now, &tmv);
  for (int day = -1; day <= 2; day++) {
    struct tm c = tmv;
    c.tm_mday += day;
    c.tm_hour = hour;
    c.tm_min = minute;
    c.tm_sec = 0;
    c.tm_isdst = -1;
    time_t occ = mktime(&c);
    if (occ + windowSec > now) return occ;
  }
  return 0;
}

bool inPreheatWindow(time_t now, time_t occ, int leadMin) {
  return occ > 0 && now >= occ - (time_t)leadMin * 60 && now < occ;
}

}  // namespace alarm_clock

#ifndef HOST_TEST
#include "settings.h"
#include "environment.h"
#include "switchbot.h"
#include "netclient.h"
#include "eventlog.h"

namespace alarm_clock {

static bool g_ringing = false, g_test = false;
static bool g_pendingRing = false;
static uint8_t g_snoozes = 0;       // snoozes used for the alarm that is ringing now   // a ring started outside update() (test / demo) still has to be announced
static uint32_t g_ringStart = 0, g_lastEval = 0;
static uint32_t g_deadline;
static time_t g_snoozeUntil = 0;
static char g_preNote[80] = "no preheat yet";

void begin() {
  if (settings::get().preNote[0]) strlcpy(g_preNote,settings::get().preNote,sizeof(g_preNote));
}
bool locked() { return settings::get().catchMe && (g_ringing || g_snoozeUntil); }

bool ringing() { return g_ringing; }
uint8_t snoozeCount() { return g_snoozes; }
uint8_t snoozesLeft() { return g_snoozes >= ALARM_MAX_SNOOZES ? 0 : ALARM_MAX_SNOOZES - g_snoozes; }
bool snoozed() { return g_snoozeUntil != 0; }
time_t snoozeUntil() { return g_snoozeUntil; }
const char* lastPreheatNote() { return g_preNote; }

time_t nextOccurrence() {
  const Settings& s = settings::get();
  if (!s.alarmOn || !net::timeValid()) return 0;
  return occurrenceFor(time(nullptr), s.alarmHour, s.alarmMin, 0);
}

void set(uint8_t h, uint8_t m) {
  if (locked()) return;
  Settings& s = settings::get();
  s.alarmHour = h;
  s.alarmMin = m;
  s.alarmOn = true;
  settings::save();
  g_snoozeUntil = 0;
  LOGI("ALARM", "alarm set for %02u:%02u", h, m);
}

void cancel() {
  if (locked()) return;
  Settings& s = settings::get();
  s.alarmOn = false;
  settings::save();
  g_snoozeUntil = 0;
  g_ringing = false;
  g_snoozes = 0;
  LOGI("ALARM", "daily alarm disabled");
}

void startTest() {
  if (locked()) return;
  g_test = true;
  g_ringing = true;
  g_ringStart = millis();
  g_snoozeUntil = 0;
  g_snoozes = 0;
  g_pendingRing = true;
  LOGI("ALARM", "test alarm ringing");
}

bool snooze(uint8_t minutes) {
  if (!g_ringing) return false;
  if (locked()) minutes = 5;
  if (minutes < 1 || minutes > 30) minutes = settings::get().snoozeMin;
  if (g_snoozes >= ALARM_MAX_SNOOZES) {
    LOGI("ALARM", "snooze refused: limit of %d reached, get up!", ALARM_MAX_SNOOZES);
    return false;
  }
  g_snoozes++;
  g_ringing = false;
  time_t now = net::timeValid() ? time(nullptr) : 0;
  // without valid time a test snooze still works using a relative clock
  g_deadline = millis() + minutes * 60000UL;
  g_snoozeUntil = now ? now + minutes * 60 : (time_t)(millis() / 1000) + minutes * 60;
  LOGI("ALARM", "snoozed for %u min (%u of %d)", minutes, g_snoozes, ALARM_MAX_SNOOZES);
  return true;
}

bool snoozeSeconds(uint16_t seconds) {
  if (locked()) return false;
  g_deadline = millis() + seconds * 1000UL;
  bool already = !g_ringing && g_snoozeUntil;   // demo: shorten a snooze that was just counted
  if (!already) {
    if (g_snoozes >= ALARM_MAX_SNOOZES) return false;
    g_snoozes++;
  }
  g_ringing = false;
  time_t now = net::timeValid() ? time(nullptr) : (time_t)(millis() / 1000);
  g_snoozeUntil = now + seconds;
  LOGI("ALARM", "snoozed for %u s (demo)", seconds);
  return true;
}

bool isTest() { return g_test; }

void stopRinging() { if (!locked()) finish(); }

void finish() {
  g_ringing = false;
  g_pendingRing = false;
  g_snoozeUntil = 0;
  g_snoozes = 0;
  g_test = false;
  LOGI("ALARM", "alarm stopped");
}

static void handlePreheat(time_t now, Settings& s) {
  if (!s.autoHeat || !s.alarmOn) return;
  time_t occ = occurrenceFor(now, s.alarmHour, s.alarmMin, 0);
  if (!inPreheatWindow(now, occ, s.preheatMin)) return;
  if (s.lastPreheatFor == (int64_t)occ) return;         // already decided for this morning
  env::Reading r = env::read();
  if (!r.valid) {
    // keep trying for 10 minutes into the window, then give up for this morning
    if (now < occ-2 && now < occ - (time_t)s.preheatMin * 60 + 600) return;
    s.lastPreheatFor = occ;
    s.requestedAt=0;
    strlcpy(g_preNote, "skipped: temperature sensor not valid", sizeof(g_preNote));
    LOGE("HEAT", "%s", g_preNote);
    return;
  }
  // decision is final for this occurrence: persist BEFORE acting, so a reboot cannot press twice
  s.lastPreheatFor = occ;
  s.requestedAt=0;
  strlcpy(s.preNote,"decision recorded, outcome unknown",sizeof(s.preNote));
  settings::save();
  if (r.tempC >= s.targetTemp) {
    snprintf(g_preNote, sizeof(g_preNote), "skipped: %.1fC >= target %.1fC", r.tempC, s.targetTemp);
    LOGI("HEAT", "%s", g_preNote);
    return;
  }
  heater::Decision d = heater::press("auto-preheat");
  if (d.allowed) s.requestedAt=now;
  snprintf(g_preNote, sizeof(g_preNote), "%s%.1fC < %.1fC: %s", d.allowed ? "requested: " : "skipped: ", r.tempC, s.targetTemp, d.reason);
  LOGI("HEAT", "preheat: %s", g_preNote);
}

Event update() {
  uint32_t ms = millis();
  if (g_pendingRing) {                  // test alarm: hand RING to the robot immediately
    g_pendingRing = false;
    if (g_ringing) return RING;
  }
  if (g_ringing && ms - g_ringStart > ALARM_RING_MAX_MS) {
    g_ringing = false;
    g_test = false;
    g_snoozes = 0;
    LOGI("ALARM", "nobody stopped the alarm, gave up after 10 min");
    return RING_TIMEOUT;
  }
  if (ms - g_lastEval < 1000) return NONE;
  g_lastEval = ms;

  // snooze works with or without valid wall-clock time
  if (g_snoozeUntil) {
    if ((int32_t)(ms - g_deadline) >= 0) {
      g_snoozeUntil = 0;
      g_ringing = true;
      g_ringStart = ms;
      LOGI("ALARM", "snooze over");
      return RING;
    }
  }
  if (!net::timeValid()) return NONE;
  time_t now = time(nullptr);
  Settings& s = settings::get();

  int64_t before = s.lastPreheatFor;
  handlePreheat(now, s);
  bool preheatChanged = before != s.lastPreheatFor;
  if (preheatChanged) {
    strlcpy(s.preNote,g_preNote,sizeof(s.preNote));
    settings::save();
  }

  if (s.alarmOn && !g_ringing) {
    time_t occ = occurrenceFor(now, s.alarmHour, s.alarmMin, ALARM_FIRE_WINDOW_S);
    if (occ && now >= occ && s.lastAlarmFired != (int64_t)occ) {
      s.lastAlarmFired = occ;      // persisted first: a reboot during ringing will not ring again
      settings::save();
      g_snoozeUntil = 0;
      g_snoozes = 0;
      g_test = false;
      g_ringing = true;
      g_ringStart = ms;
      LOGI("ALARM", "ringing for %02u:%02u", s.alarmHour, s.alarmMin);
      return RING;
    }
  }
  if (preheatChanged) return strncmp(g_preNote, "skipped", 7) == 0 ? PREHEAT_SKIPPED : PREHEAT_PRESSED;
  return NONE;
}

}  // namespace alarm_clock
#endif
