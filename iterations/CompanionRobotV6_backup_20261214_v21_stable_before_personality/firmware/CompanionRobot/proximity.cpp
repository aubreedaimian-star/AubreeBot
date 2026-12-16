#include "proximity.h"
#include "config.h"
#include "pins.h"
#include "eventlog.h"
#include "motor.h"
#include "proximity_logic.h"
#include <Wire.h>

// The VL53L0X driver is the Pololu library. If it is not installed the firmware still builds and
// proximity stays "not available" (and the status says so) - it never pretends to protect anything.
#if defined(__has_include)
#  if __has_include(<VL53L0X.h>) && !defined(HOST_TEST)
#    include <VL53L0X.h>
#    define PROX_HAVE_LIB 1
#  endif
#endif
#ifndef PROX_HAVE_LIB
#  define PROX_HAVE_LIB 0
#endif

namespace proximity {

static proxlogic::Tracker g_trk;
static proxlogic::WakeGate g_wake;
static bool g_ready = false;
static uint32_t g_lastPoll = 0, g_reads = 0, g_errors = 0, g_lastLog = 0;
static bool g_arrived = false, g_obstacleStop = false;
static uint8_t g_consecErrors = 0;

#if PROX_HAVE_LIB
static VL53L0X g_sensor;
#endif

void begin() {
#if PROX_HAVE_LIB
  Wire.beginTransmission(0x29);
  if (Wire.endTransmission() != 0) { LOGE("PROX", "no device at 0x29 (VL53L0X not wired?) - no obstacle protection"); return; }
  g_sensor.setTimeout(0);                                // we poll the ready flag ourselves, never wait
  if (!g_sensor.init()) { LOGE("PROX", "VL53L0X init failed (is it an L1X?) - no obstacle protection"); return; }
  g_sensor.setMeasurementTimingBudget(33000);            // ~30 ms per measurement
  g_sensor.startContinuous(PROX_POLL_MS);
  g_ready = true;
  LOGI("PROX", "VL53L0X ready (range ~30..%d mm, obstacle stop < %d mm)", PROX_VALID_MAX_MM, PROX_OBSTACLE_MM);
#else
  LOGE("PROX", "VL53L0X library (Pololu) not installed - proximity disabled, NO obstacle protection");
#endif
}

void update(uint32_t now) {
#if PROX_HAVE_LIB
  if (!g_ready) return;
  if (now - g_lastPoll < PROX_POLL_MS / 2) return;
  g_lastPoll = now;
  if ((g_sensor.readReg(VL53L0X::RESULT_INTERRUPT_STATUS) & 0x07) == 0) return;   // no new result yet
  uint16_t mm = g_sensor.readRangeContinuousMillimeters();
  bool ok = !g_sensor.timeoutOccurred();
  g_reads++;
  if (!ok) {
    g_errors++;
    if (g_consecErrors < 255) g_consecErrors++;
  } else {
    g_consecErrors = 0;
  }
  proxlogic::Event ev = g_trk.feed(now, ok, mm);
  if (ev == proxlogic::EV_ARRIVED) { g_arrived = true; LOGI("PROX", "someone arrived (%d mm)", g_trk.mm); }
  else if (ev == proxlogic::EV_LEFT) LOGI("PROX", "someone left");
  g_wake.update(now, g_trk.fresh(now), g_trk.mm);
#else
  (void)now;
#endif
}

void guard(uint32_t now) {
  if (!motor::drivingForward()) return;
  if (!g_ready) return;                                  // no sensor: no guard (status says so)
  bool stale = g_trk.everOk && !g_trk.fresh(now);        // sensor worked before and went quiet: fail safe
  if (g_trk.obstacle(now) || stale) {
    motor::stop(stale ? "proximity sensor silent" : "obstacle ahead");
    g_obstacleStop = true;
    if (now - g_lastLog > 1000) { g_lastLog = now; LOGI("PROX", "forward drive stopped (%s, %d mm)", stale ? "sensor silent" : "obstacle", (int)g_trk.lastRaw); }
  }
}

bool available() { return g_ready && g_trk.everOk; }
bool fresh() { return g_ready && g_trk.fresh(millis()); }
int distanceMm() { return fresh() ? (int)g_trk.mm : -1; }
bool present() { return g_ready && g_trk.near && g_trk.fresh(millis()); }
bool obstacleAhead() { return g_ready && g_trk.obstacle(millis()); }
bool consumeArrived() { bool a = g_arrived; g_arrived = false; return a; }
bool consumeObstacleStop() { bool a = g_obstacleStop; g_obstacleStop = false; return a; }

void wakeBegin() { g_wake.begin(); }
void wakeEnd() { g_wake.end(); }
bool wakeConfirmed() { return g_ready && g_wake.confirmed; }

uint32_t readCount() { return g_reads; }
uint32_t errorCount() { return g_errors; }

void printTo(Print& p) {
  if (!g_ready) { p.println("[PROX] not available (no VL53L0X answered, or library missing): NO obstacle protection"); return; }
  int d = distanceMm();
  if (d < 0) p.printf("[PROX] no fresh reading (reads=%lu errors=%lu)\n", (unsigned long)g_reads, (unsigned long)g_errors);
  else if (d >= PROX_FAR_MM) p.printf("[PROX] nothing in range | present=%d obstacle=%d reads=%lu errors=%lu\n", present(), obstacleAhead(), (unsigned long)g_reads, (unsigned long)g_errors);
  else p.printf("[PROX] %d mm | present=%d obstacle=%d reads=%lu errors=%lu\n", d, present(), obstacleAhead(), (unsigned long)g_reads, (unsigned long)g_errors);
}

}  // namespace proximity
