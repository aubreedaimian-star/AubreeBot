#include "wakelog.h"
#include <math.h>
#include <limits.h>
#ifndef HOST_TEST
#include <Preferences.h>
#include "eventlog.h"
#endif

namespace wakelog {

uint16_t minutesBetween(uint32_t a, uint32_t b) {
  if (b <= a) return 0;
  uint32_t m = (b - a + 30) / 60;
  return m > 0xFFFE ? 0xFFFE : (uint16_t)m;
}

int16_t toX10(float t) {
  if (isnan(t) || t < -50 || t > 80) return INT16_MIN;
  return (int16_t)lroundf(t * 10.0f);
}

static Morning g_days[DAYS];      // ring buffer, g_days[0] = most recent
static bool g_open = false;

#ifndef HOST_TEST
static void save() {
  Preferences p;
  if (!p.begin("companion_wake", false)) return;
  p.putBytes("days", g_days, sizeof(g_days));
  p.end();
}
void begin() {
  memset(g_days, 0, sizeof(g_days));
  Preferences p;
  if (p.begin("companion_wake", true)) {
    if (p.getBytesLength("days") == sizeof(g_days)) p.getBytes("days", g_days, sizeof(g_days));
    p.end();
  }
  LOGI("WAKE", "wake-up log: %d mornings stored", count());
}
#else
static void save() {}
void begin() { memset(g_days, 0, sizeof(g_days)); g_open = false; }
#endif

void ringStarted(uint32_t epoch, float tempC, bool preheated) {
  if (g_open) return;
  memmove(&g_days[1], &g_days[0], sizeof(Morning) * (DAYS - 1));
  g_days[0] = {epoch, 0xFFFF, 0, (uint8_t)(preheated ? 1 : 0), toX10(tempC), INT16_MIN};
  g_open = true;
  save();
}

void gotUp(uint32_t epoch, uint8_t snoozes, float tempC) {
  if (!g_open) return;
  g_days[0].minutesToUp = minutesBetween(g_days[0].ringEpoch, epoch);
  g_days[0].snoozes = snoozes;
  g_days[0].tempUpX10 = toX10(tempC);
  g_open = false;
  save();
}

void gaveUp() {
  if (!g_open) return;
  g_open = false;
  save();
}

int count() {
  int n = 0;
  while (n < DAYS && g_days[n].ringEpoch) n++;
  return n;
}
Morning get(int i) { return (i >= 0 && i < DAYS) ? g_days[i] : Morning{0, 0xFFFF, 0, 0, INT16_MIN, INT16_MIN}; }
bool sessionOpen() { return g_open; }

}  // namespace wakelog
