#include "environment.h"
#include "settings.h"
#include "config.h"
#include "eventlog.h"
#include <Wire.h>

namespace env {

enum Phase { IDLE, MEASURING };
static Phase g_phase = IDLE;
static uint8_t g_addr = 0;
static uint32_t g_lastStart = 0, g_cmdAt = 0, g_lastGood = 0;
static bool g_everGood = false;
static float g_raw = NAN;
static float g_t = NAN, g_h = NAN;
static uint32_t g_good = 0, g_fail = 0, g_consecutiveFail = 0;
static const char* g_err = "not started";

// minute history
static float g_histT[ENV_HISTORY_POINTS], g_histH[ENV_HISTORY_POINTS];
static uint32_t g_histAt[ENV_HISTORY_POINTS];
static int g_histHead = 0, g_histCount = 0;
static uint32_t g_lastHist = 0;
static float g_sumT = 0, g_sumH = 0;
static int g_sumN = 0;

uint8_t crc8(const uint8_t* d, int n) {
  uint8_t crc = 0xFF;
  for (int i = 0; i < n; i++) {
    crc ^= d[i];
    for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
  }
  return crc;
}

bool decode(const uint8_t raw[6], float& t, float& h) {
  if (crc8(raw, 2) != raw[2] || crc8(raw + 3, 2) != raw[5]) return false;
  uint16_t rawT = (uint16_t)((raw[0] << 8) | raw[1]);
  uint16_t rawH = (uint16_t)((raw[3] << 8) | raw[4]);
  t = -45.0f + 175.0f * rawT / 65535.0f;
  h = 100.0f * rawH / 65535.0f;
  return true;
}

static bool present(uint8_t a) {
  Wire.beginTransmission(a);
  return Wire.endTransmission() == 0;
}

static void fail(const char* why) {
  g_err = why;
  g_fail++;
  g_consecutiveFail++;
  g_phase = IDLE;
  if (g_consecutiveFail == 1 || g_consecutiveFail % 12 == 0) LOGE("ENV", "SHT3X %s (x%u)", why, (unsigned)g_consecutiveFail);
  if (g_consecutiveFail >= 3) g_addr = 0;     // probe both addresses again next cycle
}

void begin() {
  g_lastStart = millis() - ENV_PERIOD_MS;      // measure right away
}

static void addHistory(uint32_t now) {
  if (g_sumN == 0) return;
  g_histT[g_histHead] = g_sumT / g_sumN;
  g_histH[g_histHead] = g_sumH / g_sumN;
  g_histAt[g_histHead] = now;
  g_histHead = (g_histHead + 1) % ENV_HISTORY_POINTS;
  if (g_histCount < ENV_HISTORY_POINTS) g_histCount++;
  g_sumT = g_sumH = 0;
  g_sumN = 0;
}

void update(uint32_t now) {
  if (now - g_lastHist >= 60000) {
    g_lastHist = now;
    addHistory(now);
  }
  if (g_phase == IDLE) {
    if (now - g_lastStart < ENV_PERIOD_MS) return;
    g_lastStart = now;
    if (!g_addr) {
      g_addr = present(0x44) ? 0x44 : (present(0x45) ? 0x45 : 0);
      if (!g_addr) { fail("not found at 0x44/0x45"); return; }
      LOGI("ENV", "SHT3X found at 0x%02X", g_addr);
    }
    Wire.beginTransmission(g_addr);
    Wire.write(0x24);   // single shot, high repeatability, no clock stretching
    Wire.write(0x00);
    if (Wire.endTransmission() != 0) { fail("no ACK on measure command"); return; }
    g_cmdAt = now;
    g_phase = MEASURING;
    return;
  }
  if (now - g_cmdAt < ENV_MEASURE_MS) return;
  g_phase = IDLE;
  uint8_t d[6];
  if (Wire.requestFrom(g_addr, (uint8_t)6) != 6) {
    while (Wire.available()) Wire.read();
    fail("short read");
    return;
  }
  for (int i = 0; i < 6; i++) d[i] = Wire.read();
  float t, h;
  if (!decode(d, t, h)) { fail("CRC error"); return; }
  if (t < -20.0f || t > 60.0f || h < 0.0f || h > 100.0f) { fail("implausible value"); return; }
  if (g_consecutiveFail) LOGI("ENV", "SHT3X recovered after %u failures", (unsigned)g_consecutiveFail);
  g_consecutiveFail = 0;
  bool reset = !g_everGood || now - g_lastGood >= ENV_STALE_MS;
  if (!reset && (fabsf(t-g_t)>4 || fabsf(h-g_h)>20)) {
    fail("abrupt change");
    return;
  }
  g_raw = t;
  g_t = reset ? t : g_t + 0.3f * (t-g_t);
  g_h = reset ? h : g_h + 0.3f * (h-g_h);
  g_lastGood = now;
  g_everGood = true;
  g_good++;
  g_err = "ok";
  g_sumT += read().tempC;
  g_sumH += g_h;
  g_sumN++;
}

Reading read() {
  Reading r;
  uint32_t age = g_everGood ? millis() - g_lastGood : UINT32_MAX;
  r.ageMs = age;
  r.valid = g_everGood && age < ENV_STALE_MS;
  r.rawC = g_raw;
#ifdef HOST_TEST
  r.offsetC = 0;
  r.calibrated = false;
#else
  r.offsetC = settings::get().offsetC;
  r.calibrated = settings::get().calibrated;
#endif
  r.tempC = r.valid ? g_t + r.offsetC : NAN;
  r.humidity = r.valid ? g_h : NAN;
  return r;
}

bool sensorPresent() { return g_addr != 0; }
uint8_t address() { return g_addr; }
const char* lastError() { return g_err; }
uint32_t goodCount() { return g_good; }
uint32_t failCount() { return g_fail; }

int history(float* temps, float* hums, uint32_t* ageSec, int max) {
  int n = g_histCount < max ? g_histCount : max;
  uint32_t now = millis();
  for (int i = 0; i < n; i++) {
    int idx = (g_histHead - n + i + ENV_HISTORY_POINTS) % ENV_HISTORY_POINTS;
    temps[i] = g_histT[idx];
    hums[i] = g_histH[idx];
    ageSec[i] = (now - g_histAt[idx]) / 1000;
  }
  return n;
}

}  // namespace env
