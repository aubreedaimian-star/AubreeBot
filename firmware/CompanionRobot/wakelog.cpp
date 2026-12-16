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
  p.putBytes("days7", g_days, sizeof(g_days));
  p.end();
}
void begin() {
  memset(g_days, 0, sizeof(g_days));
  Preferences p;
  if (p.begin("companion_wake", true)) {
    if (p.getBytesLength("days7") == sizeof(g_days)) {
      p.getBytes("days7", g_days, sizeof(g_days));
      if (!strcmp(g_days[0].method,"ringing")) strcpy(g_days[0].method,"interrupted");
    } else {
      // V6 stored a 12-byte prefix per morning.
      uint8_t legacy[DAYS][12];
      if (p.getBytes("days", legacy, sizeof legacy)==sizeof legacy)
        for (int i=0; i<DAYS; i++) memcpy(&g_days[i], legacy[i], 12);
    }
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

void touchAt(uint32_t epoch) {
  if (!g_open || g_days[0].firstTouch) return;
  g_days[0].firstTouch = epoch;
  save();
}
void noteSnooze(uint8_t n) {
  if (g_open) { g_days[0].snoozes=n; save(); }
}
void details(uint32_t scheduled, float humidity, uint32_t requested, const char* result) {
  if (!g_open) return;
  Morning& m=g_days[0];
  m.scheduled=scheduled;
  m.requested=requested;
  m.humidityX10=isfinite(humidity) ? lroundf(humidity*10) : INT16_MIN;
  strcpy(m.method,"ringing");
  snprintf(m.result,sizeof m.result,"%s",result);
  save();
}
void verdict(uint32_t press, const char* result) {
  Morning& m=g_days[0];
  if (!m.preheated || !press || !m.requested || press<m.requested || press-m.requested>30) return;
  if (!strcmp(m.result,result) || !strcmp(result,"none")) return;
  snprintf(m.result,sizeof m.result,"%s",result);
  save();
}
void gotUp(uint32_t epoch, uint8_t snoozes, float tempC, const char* method) {
  if (!g_open) return;
  g_days[0].confirmed=epoch;
  snprintf(g_days[0].method,sizeof g_days[0].method,"%s",method);
  g_days[0].minutesToUp = minutesBetween(g_days[0].ringEpoch, epoch);
  g_days[0].snoozes = snoozes;
  g_days[0].tempUpX10 = toX10(tempC);
  g_open = false;
  save();
}

void gaveUp(const char* method) {
  if (!g_open) return;
  snprintf(g_days[0].method,sizeof g_days[0].method,"%s",method);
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
