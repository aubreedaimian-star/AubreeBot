#include "insight.h"
#include "config.h"
#include "eventlog.h"
#include "environment.h"
#include "settings.h"
#include <math.h>
#include <time.h>

#ifndef HOST_TEST
#include <Preferences.h>
#include "switchbot.h"
#include "heater_node.h"
#include "netclient.h"
#endif

namespace insight {

// ================================================================ pure helpers
Comfort comfortOf(float t, float target) {
  if (isnan(t)) return C_UNKNOWN;
  if (t >= COMFORT_HOT_C) return C_HOT;
  if (t <= target - COMFORT_COLD_BELOW) return C_COLD;
  if (t <= target - COMFORT_CHILLY_BELOW) return C_CHILLY;
  if (t >= target + COMFORT_WARM_ABOVE) return C_WARM;
  return C_COMFY;
}

Humid humidOf(float rh) {
  if (isnan(rh)) return H_UNKNOWN;
  if (rh < HUMID_DRY_BELOW) return H_DRY;
  if (rh > HUMID_DAMP_ABOVE) return H_DAMP;
  return H_OK;
}

int comfortScore(float t, float rh, float target) {
  if (isnan(t)) return -1;
  // 100 at the target, -12 per degree away (cold counts a bit more), humidity outside 40-60 % costs up to 25
  float dt = t - target;
  float pen = dt < 0 ? -dt * 14.0f : dt * 10.0f;
  if (!isnan(rh)) {
    if (rh < 40) pen += (40 - rh) * 1.0f;
    else if (rh > 60) pen += (rh - 60) * 1.0f;
  }
  int s = (int)lroundf(100.0f - pen);
  return s < 0 ? 0 : s > 100 ? 100 : s;
}

float trendPerHour(const float* temps, const uint32_t* ageSec, int n, int windowMin) {
  double sx = 0, sy = 0, sxx = 0, sxy = 0;
  int k = 0;
  uint32_t lim = (uint32_t)windowMin * 60;
  for (int i = 0; i < n; i++) {
    if (ageSec[i] > lim || isnan(temps[i])) continue;
    double x = -(double)ageSec[i] / 3600.0;     // hours, now = 0
    sx += x; sy += temps[i]; sxx += x * x; sxy += x * temps[i];
    k++;
  }
  if (k < 8) return NAN;                        // need ~8 minutes of data
  double den = k * sxx - sx * sx;
  if (fabs(den) < 1e-9) return NAN;
  return (float)((k * sxy - sx * sy) / den);
}

HeatCheck evaluateHeat(float startC, float nowC, float maxC, uint32_t elapsedMs) {
  if (isnan(startC) || isnan(nowC)) return HC_NO_DATA;
  if (maxC - startC >= HEAT_CONFIRM_RISE_C) return HC_CONFIRMED;
  if (startC - nowC >= HEAT_FELL_C) return HC_FELL;
  if (elapsedMs >= HEAT_VERIFY_WINDOW_MS) return HC_NO_RISE;
  return HC_WATCHING;
}

bool heatingEnded(float peakC, float nowC, uint32_t sinceConfirmMs) {
  if (isnan(peakC) || isnan(nowC)) return false;
  return sinceConfirmMs >= HEAT_END_MIN_MS && peakC - nowC >= HEAT_END_DROP_C;
}

const char* comfortName(Comfort c) {
  static const char* n[] = {"unknown", "cold", "chilly", "comfy", "warm", "hot"};
  return (unsigned)c < 6 ? n[c] : "?";
}
const char* humidName(Humid h) {
  static const char* n[] = {"unknown", "dry", "ok", "damp"};
  return (unsigned)h < 4 ? n[h] : "?";
}
const char* heatName(HeatCheck h) {
  static const char* n[] = {"none", "watching", "confirmed", "no_rise", "fell", "no_data"};
  return (unsigned)h < 6 ? n[h] : "?";
}

#ifndef HOST_TEST
// ================================================================ state
static Status g_s = {C_UNKNOWN, H_UNKNOWN, NAN, -1, HC_NONE, NAN, 0, 0, false, 60};
static uint32_t g_lastEval = 0;
static uint32_t g_watchedPress = 0;     // bot lastPressMs we already started a watch for
static uint32_t g_watchedNode = 0;      // heater node accept time we already started a watch for
static uint32_t g_watchStart = 0;
static float g_watchMax = NAN, g_peak = NAN;
static uint32_t g_confirmedAt = 0;
static Comfort g_pendingComfort = C_UNKNOWN;
static uint32_t g_pendingSince = 0;
static uint32_t g_lastDecay = 0;
static int g_savedBond = -1;
static uint32_t g_lastBondSave = 0;
static Preferences g_prefs;

void begin() {
  if (g_prefs.begin("companion_pet", false)) {
    g_s.bond = g_prefs.getUChar("bond", 60);
    g_prefs.end();
  }
  g_savedBond = g_s.bond;
  g_lastDecay = millis();
}

static void saveBond(uint32_t now, bool force) {
  if (g_s.bond == g_savedBond) return;
  if (!force && now - g_lastBondSave < 10UL * 60UL * 1000UL) return;   // flash wear: max every 10 min
  if (g_prefs.begin("companion_pet", false)) {
    g_prefs.putUChar("bond", (uint8_t)g_s.bond);
    g_prefs.end();
  }
  g_savedBond = g_s.bond;
  g_lastBondSave = now;
}

void onPet(int amount) {
  int b = g_s.bond + amount;
  g_s.bond = b > 100 ? 100 : b < 0 ? 0 : b;
  g_lastDecay = millis();
}

static bool daytime() {
  if (!net::timeValid()) return true;
  time_t t = time(nullptr);
  struct tm tmv;
  localtime_r(&t, &tmv);
  return tmv.tm_hour >= 8 && tmv.tm_hour < 23;
}

Status status() { return g_s; }

// 24 h of room history for the pet app: one point every 10 minutes (144 x 3 bytes in RAM)
static const int DAY_SLOTS = 144;
static const uint32_t DAY_SLOT_MS = 600000;
static int16_t g_dayT[DAY_SLOTS];
static uint8_t g_dayH[DAY_SLOTS];
static int g_dayN = 0, g_dayHead = 0;
static uint32_t g_lastDaySlot = 0;

static void dayTick(uint32_t now, const env::Reading& r) {
  if (!r.valid || (g_lastDaySlot && now - g_lastDaySlot < DAY_SLOT_MS)) return;
  g_lastDaySlot = now;
  g_dayT[g_dayHead] = (int16_t)lroundf(r.tempC * 10.0f);
  g_dayH[g_dayHead] = (uint8_t)constrain((int)lroundf(r.humidity), 0, 100);
  g_dayHead = (g_dayHead + 1) % DAY_SLOTS;
  if (g_dayN < DAY_SLOTS) g_dayN++;
}

int dayHistory(int16_t* tX10, uint8_t* rh, int max) {
  int n = g_dayN < max ? g_dayN : max;
  int start = (g_dayHead - n + DAY_SLOTS) % DAY_SLOTS;
  for (int i = 0; i < n; i++) {
    tX10[i] = g_dayT[(start + i) % DAY_SLOTS];
    rh[i] = g_dayH[(start + i) % DAY_SLOTS];
  }
  return n;
}

Event update(uint32_t now) {
  // bond decay (daytime only: nobody pets a robot while asleep)
  if (now - g_lastDecay >= BOND_DECAY_EVERY_MS) {
    g_lastDecay = now;
    if (daytime() && g_s.bond > 0) g_s.bond--;
  }
  saveBond(now, false);

  if (now - g_lastEval < 30000 && g_lastEval) return E_NONE;
  g_lastEval = now;

  env::Reading r = env::read();
  dayTick(now, r);
  const Settings& st = settings::get();
  float t = r.valid ? r.tempC : NAN;
  float h = r.valid ? r.humidity : NAN;
  g_s.humid = humidOf(h);
  g_s.comfortScore = comfortScore(t, h, st.targetTemp);

  static float temps[ENV_HISTORY_POINTS], hums[ENV_HISTORY_POINTS];
  static uint32_t ages[ENV_HISTORY_POINTS];
  int n = env::history(temps, hums, ages, ENV_HISTORY_POINTS);
  g_s.trendPerHour = trendPerHour(temps, ages, n, 30);

  Event ev = E_NONE;

  // ---- heater closed loop: start a watch after every finished press attempt
  bot::Status b = bot::status();
  uint32_t nodeAt = node::lastAcceptedMs();
  bool nodeNew = nodeAt && nodeAt != g_watchedNode;
  bool botNew = !b.busy && b.press == bot::PHYSICAL_STATE_UNKNOWN && b.lastPressMs && b.lastPressMs != g_watchedPress;
  if (nodeNew || botNew) {
    if (nodeNew) g_watchedNode = nodeAt;
    if (botNew) g_watchedPress = b.lastPressMs;
    g_watchStart = now;
    g_s.heatStartC = t;
    g_watchMax = t;
    g_peak = t;
    g_s.heatRiseC = 0;
    g_s.heatTimerEnded = false;
    g_confirmedAt = 0;
    g_s.heat = isnan(t) ? HC_NO_DATA : HC_WATCHING;
    if (nodeNew) LOGI("INSIGHT", "heater watch started at %.2f C (heater node accepted the press)", t);
    else LOGI("INSIGHT", "heater watch started at %.2f C (Bot %s)", t, b.acknowledged ? "acknowledged" : "did NOT acknowledge");
  }
  if (g_s.heat == HC_WATCHING && !isnan(t)) {
    if (isnan(g_watchMax) || t > g_watchMax) g_watchMax = t;
    g_s.heatRiseC = g_watchMax - g_s.heatStartC;
    HeatCheck v = evaluateHeat(g_s.heatStartC, t, g_watchMax, now - g_watchStart);
    if (v != HC_WATCHING) {
      g_s.heat = v;
      if (v == HC_CONFIRMED) { g_confirmedAt = now; g_peak = g_watchMax; ev = E_HEAT_CONFIRMED; }
      else if (v == HC_NO_RISE) ev = E_HEAT_NO_RISE;
      else if (v == HC_FELL) ev = E_HEAT_FELL;
      LOGI("INSIGHT", "heater verdict: %s (start %.2f, now %.2f, max %.2f C after %u min)", heatName(v),
           g_s.heatStartC, t, g_watchMax, (unsigned)((now - g_watchStart) / 60000));
    }
  } else if (g_s.heat == HC_CONFIRMED && !g_s.heatTimerEnded && !isnan(t)) {
    if (t > g_peak) g_peak = t;
    if (heatingEnded(g_peak, t, now - g_confirmedAt)) {
      g_s.heatTimerEnded = true;
      LOGI("INSIGHT", "room cooling again (peak %.2f, now %.2f C): heater timer probably ended", g_peak, t);
      if (ev == E_NONE) ev = E_HEAT_ENDED;
    }
  }
  if (g_s.heat != HC_NONE) g_s.heatElapsedS = (now - g_watchStart) / 1000;

  // ---- comfort class with 2 min hysteresis so 0.1 C noise does not flip it
  Comfort c = comfortOf(t, st.targetTemp);
  if (c != g_s.comfort) {
    if (c != g_pendingComfort) { g_pendingComfort = c; g_pendingSince = now; }
    else if (now - g_pendingSince >= 120000 || g_s.comfort == C_UNKNOWN) {
      LOGI("INSIGHT", "room is now %s (%.1f C, target %.1f)", comfortName(c), t, st.targetTemp);
      g_s.comfort = c;
      if (ev == E_NONE) ev = E_COMFORT_CHANGED;
    }
  } else {
    g_pendingComfort = c;
  }
  return ev;
}
#endif  // HOST_TEST

}  // namespace insight
