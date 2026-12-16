#include "settings.h"
#include "config.h"
#include <Preferences.h>

namespace settings {

static Settings g;
static Settings saved;
static char g_migration[96] = "not run";

static void defaults(Settings& s) {
  memset(&s, 0, sizeof(s));
  s.volume = AUDIO_VOLUME_DEFAULT;
  s.alarmHour = ALARM_DEFAULT_HOUR;
  s.alarmMin = ALARM_DEFAULT_MIN;
  s.snoozeMin = SNOOZE_DEFAULT_MIN;
  s.targetTemp = TARGET_TEMP_DEFAULT;
  s.preheatMin = PREHEAT_DEFAULT_MIN;
  s.autoHeat = false;
  s.heatControl = false;
  s.greetOn = true;
  s.wakeConfirm = false;
  strlcpy(s.botMac, BOT_MAC, sizeof(s.botMac));
}

static void clampSettings(Settings& s) {
  if (s.volume > AUDIO_VOLUME_MAX) s.volume = AUDIO_VOLUME_MAX;
  if (s.alarmHour > 23) s.alarmHour = ALARM_DEFAULT_HOUR;
  if (s.alarmMin > 59) s.alarmMin = ALARM_DEFAULT_MIN;
  if (s.snoozeMin < 1 || s.snoozeMin > 30) s.snoozeMin = SNOOZE_DEFAULT_MIN;
  if (!(s.targetTemp >= 10.0f && s.targetTemp <= 26.0f)) s.targetTemp = TARGET_TEMP_DEFAULT;
  if (s.preheatMin < 5 || s.preheatMin > 180) s.preheatMin = PREHEAT_DEFAULT_MIN;
  s.botMac[sizeof(s.botMac) - 1] = 0;
}

// The previous firmware used other namespaces (the V6_alarm "robot" namespace, and possibly a
// "skydom" namespace in the lost SkydomV6 build). Copy over only keys we understand, once.
static void migrate(Preferences& dst) {
  if (dst.isKey("migrated")) {
    strlcpy(g_migration, "already done", sizeof(g_migration));
    return;
  }
  const char* names[] = {"skydom", "robot"};
  int copied = 0;
  char from[24] = "";
  for (const char* ns : names) {
    Preferences old;
    if (!old.begin(ns, true)) continue;      // namespace does not exist
    if (old.isKey("ah")) { g.alarmHour = old.getInt("ah", g.alarmHour); copied++; }
    if (old.isKey("am")) { g.alarmMin = old.getInt("am", g.alarmMin); copied++; }
    if (old.isKey("aon")) { g.alarmOn = old.getBool("aon", g.alarmOn); copied++; }
    if (old.isKey("il")) { g.invertA = old.getBool("il", g.invertA); copied++; }
    if (old.isKey("ir")) { g.invertB = old.getBool("ir", g.invertB); copied++; }
    if (old.isKey("botmac")) { old.getString("botmac", g.botMac, sizeof(g.botMac)); copied++; }
    // NOTE: the old "usb" key (USB single-wheel mode) is deliberately NOT migrated: it made only
    // one motor turn at a time, which is exactly the "only one side moves" symptom.
    old.end();
    if (copied) { strlcpy(from, ns, sizeof(from)); break; }
  }
  dst.putBool("migrated", true);
  if (copied) snprintf(g_migration, sizeof(g_migration), "copied %d keys from \"%s\" (old keys left untouched)", copied, from);
  else strlcpy(g_migration, "no legacy settings found", sizeof(g_migration));
}

void begin() {
  defaults(g);
  Preferences p;
  if (!p.begin(NVS_NAMESPACE, false)) {
    strlcpy(g_migration, "NVS open failed, using defaults", sizeof(g_migration));
    saved = g;
    return;
  }
  migrate(p);
  g.volume = p.getUChar("vol", g.volume);
  g.invertA = p.getBool("invA", g.invertA);
  g.invertB = p.getBool("invB", g.invertB);
  g.catchMe = p.getBool("catch", false);
  g.calibrated = p.getBool("calib", false);
  g.offsetC = p.getFloat("offset", 0);
  if (!(g.offsetC >= -5 && g.offsetC <= 5)) { g.offsetC = 0; g.calibrated = false; }
  g.alarmOn = p.getBool("alOn", g.alarmOn);
  g.alarmHour = p.getUChar("alH", g.alarmHour);
  g.alarmMin = p.getUChar("alM", g.alarmMin);
  g.snoozeMin = p.getUChar("snz", g.snoozeMin);
  g.autoHeat = p.getBool("autoHeat", g.autoHeat);
  g.heatControl = p.getBool("heatCtl", g.heatControl);
  g.greetOn = p.getBool("greet", g.greetOn);
  g.wakeConfirm = p.getBool("wakeCf", g.wakeConfirm);
  g.targetTemp = p.getFloat("tgtT", g.targetTemp);
  g.preheatMin = p.getUShort("preMin", g.preheatMin);
  if (p.isKey("botMac")) p.getString("botMac", g.botMac, sizeof(g.botMac));
  g.lastAlarmFired = p.getLong64("alFired", 0);
  g.requestedAt = p.getUInt("requestAt",0);
  if (p.isKey("preNote")) p.getString("preNote",g.preNote,sizeof(g.preNote));
  g.lastPreheatFor = p.getLong64("preFor", 0);
  p.end();
  clampSettings(g);
  saved = g;
  // values that came from migration have not been written yet
  save();
}

Settings& get() { return g; }

void save() {
  clampSettings(g);
  Preferences p;
  if (!p.begin(NVS_NAMESPACE, false)) return;
  if (g.volume != saved.volume) p.putUChar("vol", g.volume);
  if (g.invertA != saved.invertA) p.putBool("invA", g.invertA);
  if (g.invertB != saved.invertB) p.putBool("invB", g.invertB);
  if (g.catchMe != saved.catchMe) p.putBool("catch", g.catchMe);
  if (g.offsetC != saved.offsetC) p.putFloat("offset", g.offsetC);
  if (g.calibrated != saved.calibrated) p.putBool("calib", g.calibrated);
  if (g.alarmOn != saved.alarmOn) p.putBool("alOn", g.alarmOn);
  if (g.alarmHour != saved.alarmHour) p.putUChar("alH", g.alarmHour);
  if (g.alarmMin != saved.alarmMin) p.putUChar("alM", g.alarmMin);
  if (g.snoozeMin != saved.snoozeMin) p.putUChar("snz", g.snoozeMin);
  if (g.autoHeat != saved.autoHeat) p.putBool("autoHeat", g.autoHeat);
  if (g.heatControl != saved.heatControl) p.putBool("heatCtl", g.heatControl);
  if (g.greetOn != saved.greetOn) p.putBool("greet", g.greetOn);
  if (g.wakeConfirm != saved.wakeConfirm) p.putBool("wakeCf", g.wakeConfirm);
  if (g.targetTemp != saved.targetTemp) p.putFloat("tgtT", g.targetTemp);
  if (g.preheatMin != saved.preheatMin) p.putUShort("preMin", g.preheatMin);
  if (strcmp(g.botMac, saved.botMac) != 0) p.putString("botMac", g.botMac);
  if (g.lastAlarmFired != saved.lastAlarmFired) p.putLong64("alFired", g.lastAlarmFired);
  if (g.requestedAt != saved.requestedAt) p.putUInt("requestAt",g.requestedAt);
  if (strcmp(g.preNote,saved.preNote)) p.putString("preNote",g.preNote);
  if (g.lastPreheatFor != saved.lastPreheatFor) p.putLong64("preFor", g.lastPreheatFor);
  p.end();
  saved = g;
}

void printTo(Print& o) {
  o.printf("[SET] volume=%u%% invertA=%d invertB=%d\n", g.volume, g.invertA, g.invertB);
  o.printf("[SET] alarm %s %02u:%02u snooze=%u min\n", g.alarmOn ? "ON" : "off", g.alarmHour, g.alarmMin, g.snoozeMin);
  o.printf("[SET] heatControl=%s autoHeat=%s target=%.1fC preheat=%u min\n", g.heatControl ? "ENABLED" : "disabled",
           g.autoHeat ? "ON" : "off", g.targetTemp, g.preheatMin);
  o.printf("[SET] proximity: greet=%s wakeConfirm=%s\n", g.greetOn ? "on" : "off", g.wakeConfirm ? "ON" : "off");
  o.printf("[SET] botMac=%s\n", g.botMac[0] ? g.botMac : "(not set)");
  o.printf("[SET] NVS migration: %s\n", g_migration);
}

const char* migrationNote() { return g_migration; }

}  // namespace settings
