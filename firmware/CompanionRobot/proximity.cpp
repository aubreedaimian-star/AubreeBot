#include "proximity.h"
#include "config.h"
#include "pins.h"
#include "eventlog.h"
#include "motor.h"
#include "proximity_logic.h"
#include "surface_guard.h"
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
static surface::Guard g_floor;
static bool g_verified=false;
static const char* g_fault="Range driver unavailable";
static uint32_t g_retryAt=0, g_lastFrame=0;
static unsigned g_attempts=0;
static bool g_autoCal=true;

bool floorMode() {return g_floor.floorMode;}
void setFloorMode(bool floor) {
  if (floorMode()==floor) return;
  g_verified=false;
  motor::manualOnly(false);
  g_floor.floorMode=floor;
  g_floor.edgeOn=g_floor.closeOn=true;
  if(g_floor.base && g_floor.activeHazard()!=surface::CLEAR) g_floor.trip(g_floor.activeHazard());
}
bool verifyFloor(bool confirmed) {
  if(!confirmed) {g_verified=false; motor::stop("verification cleared"); return true;}
  if(!floorMode() || !edgeEnabled() || !obstacleEnabled() || motionBlock() ||
     motor::busy() || motor::remoteActive() || g_floor.recovery<surface::RECOVER_COUNT) return false;
  return g_verified=true;
}
bool autonomousReady() {
  return g_verified && floorMode() && edgeEnabled() && obstacleEnabled() && !motionBlock();
}
static const char* g_message = "Motion stopped";
static uint32_t g_lastPoll = 0, g_reads = 0, g_errors = 0, g_lastLog = 0;
static bool g_arrived = false, g_obstacleStop = false;
static uint8_t g_consecErrors = 0;

#if PROX_HAVE_LIB
static VL53L0X g_sensor;
#endif

const char* manualBlock() {
#if !LASER_GUARD
  return nullptr;                                          // range sensor ignored: manual drive is not gated by it
#endif
  if (!floorMode()) return motionBlock();
  if (!g_ready) return g_fault;
  switch (g_floor.manualRisk(millis())) {
    case surface::LOST: return "No fresh range reading";
    case surface::CLOSE: return "Floor reading below 20 mm";
    case surface::DROP: return "Floor reading above 1000 mm";
    default: return nullptr;
  }
}
const char* motionBlock() {
  if(!g_ready) return g_fault;
  if(!g_floor.base && !sampling() && !fresh()) return "No valid range return";
  if(!g_floor.base && fresh() && surface::classify(g_floor.mm)!=surface::CLEAR)
    return "Baseline outside 90-220 mm";
  return surface::label(g_floor.risk(millis()));
}
uint32_t sampleTime() { return g_floor.at; }
bool edgeEnabled() { return g_floor.edgeOn; }
bool obstacleEnabled() { return g_floor.closeOn; }
void setGuard(bool edge,bool enabled) {
  if(!enabled && !floorMode()) return;
  g_verified=false;
  if(edge) g_floor.edgeOn=enabled;
  else g_floor.closeOn=enabled;
  motor::manualOnly(!g_floor.edgeOn || !g_floor.closeOn);
  const auto hazard=g_floor.activeHazard();
  if(g_floor.base && g_floor.fresh(millis()) && hazard!=surface::CLEAR)
    g_floor.trip(hazard);
}
int floorMm() { return g_floor.base; }
int minMm() { return floorMode() ? surface::MANUAL_MIN_MM : g_floor.lower(); }
int maxMm() { return floorMode() ? surface::MANUAL_MAX_MM : g_floor.upper(); }
bool sampling() { return g_floor.sampling; }
bool canUnlock() { return g_ready && !motor::busy() && g_floor.canUnlock(millis()); }
bool unlock() { return canUnlock() && g_floor.unlock(millis()); }
bool calibrate() {
  if (!g_ready || motor::remoteActive() || motor::busy() || sampling() || !g_floor.fresh(millis())) return false;
  g_verified=false;
  g_floor.calibrate(millis());
  g_trk.reset();
  g_arrived = false;
  if (g_wake.active) g_wake.begin();
  return true;
}
const char* lastHazard() { return surface::label(g_floor.last); }
const char* stopMessage() { return g_message; }

static bool checkStep() {
#if !LASER_GUARD
  return true;                                             // range sensor ignored (see LASER_GUARD in config.h)
#endif
  const char* reason = motor::remoteActive() && !motor::exploring() ? manualBlock() : motionBlock();
  if (!reason) return true;
  g_message = reason;
  g_obstacleStop = true;
  return false;
}

void begin() {
  motor::setMotionCheck(checkStep, sampleTime);
  motor::setAutonomyCheck(autonomousReady);
  g_retryAt=millis()+5000;
  g_attempts++;
#if PROX_HAVE_LIB
  Wire.beginTransmission(0x29);
  if (Wire.endTransmission() != 0) { g_fault="No I2C ACK at 0x29"; LOGE("PROX", "no device at 0x29 (VL53L0X not wired?) - motion locked"); return; }
  g_sensor.setTimeout(100);                                // we poll the ready flag ourselves, never wait
  if (!g_sensor.init()) { g_fault="VL53L0X init failed"; LOGE("PROX", "VL53L0X init failed (is it an L1X?) - motion locked"); return; }
  if(!g_sensor.setMeasurementTimingBudget(33000)) { g_fault="VL53L0X timing error"; return; }            // ~30 ms per measurement
  g_sensor.startContinuous(PROX_POLL_MS);
  g_ready = true;
  g_lastFrame=millis();
  g_consecErrors=0;
  LOGI("PROX", "VL53L0X ready; calibrate on a flat surface before driving");
#else
  LOGE("PROX", "VL53L0X library (Pololu) not installed - proximity disabled, motion locked");
#endif
}

void update(uint32_t now) {
#if PROX_HAVE_LIB
  if (!g_ready) {
    if(g_attempts<4 && int32_t(now-g_retryAt)>=0) begin();
    return;
  }
  g_floor.tick(now);
  if(g_floor.latched) g_verified=false;
  if(now-g_lastFrame>2000 || g_consecErrors>=30) {
    motor::stop("range offline");
    g_ready=g_verified=false;
    g_fault="No valid VL53L0X frames";
    g_retryAt=now+2000;
    return;
  }
  if (now - g_lastPoll < PROX_POLL_MS / 2) return;
  g_lastPoll = now;
  const uint8_t ready = g_sensor.readReg(VL53L0X::RESULT_INTERRUPT_STATUS);
  bool ok = g_sensor.last_status == 0 && ready != 0xff;
  if (ok && !(ready & 7)) return;
  // Read status and distance together. Do not let short reads appear as a clear path.
  uint16_t mm = 0;
  uint8_t status = 0;
  if (ok) {
    Wire.beginTransmission(0x29);
    Wire.write(uint8_t(VL53L0X::RESULT_RANGE_STATUS));
    ok = Wire.endTransmission() == 0 && Wire.requestFrom(uint8_t(0x29), size_t(12)) == 12;
    if (ok) {
      status = Wire.read();
      for (int i=1; i<10; ++i) Wire.read();
      mm = uint16_t(Wire.read()) << 8;
      mm |= uint8_t(Wire.read());
      g_sensor.writeReg(VL53L0X::SYSTEM_INTERRUPT_CLEAR, 1);
      ok = g_sensor.last_status == 0 && mm != 65535;
    }
  }
  ok = ok && surface::complete(status, mm, PROX_VALID_MAX_MM);
  g_lastFrame=now;
  if(ok) g_attempts=0;
  // Wait for actual samples: setup (Wi-Fi, BLE) may take longer than
  // calibration's timeout. Retry noisy starts, never learn a new edge
  // baseline after a successful calibration.
  if(g_autoCal && !motor::remoteActive() && !motor::busy() && ok && !g_floor.base && !sampling() &&
     surface::classify(mm)==surface::CLEAR && now-g_floor.since>=1250)
      g_floor.calibrate(now);
  if (g_floor.sampling && motor::remoteActive()) g_floor.sampling=false;
  g_floor.feed(now, ok, mm);
  if(g_floor.base) g_autoCal=false;
  if(g_floor.latched || !ok) g_verified=false;
  g_reads++;
  if (!ok) {
    g_errors++;
    if (g_consecErrors < 255) g_consecErrors++;
  } else {
    g_consecErrors = 0;
  }
  // The floor itself must never count as a visitor. Only a sustained
  // obstruction above a calibrated surface can drive presence/wake logic.
  const surface::Risk risk = g_floor.risk(now);
  const bool usable = g_floor.base && ok && risk != surface::DROP;
  const uint16_t presenceMm = risk == surface::CLOSE ? mm : PROX_FAR_MM;
  if (!usable) { g_trk.reset(); if (g_wake.active) g_wake.begin(); }
  proxlogic::Event ev = g_trk.feed(now, usable, presenceMm);
  if (ev == proxlogic::EV_ARRIVED) { g_arrived = true; LOGI("PROX", "someone arrived (%d mm)", g_trk.mm); }
  else if (ev == proxlogic::EV_LEFT) LOGI("PROX", "someone left");
  g_wake.update(now, usable && g_trk.fresh(now), g_trk.mm);
#else
  (void)now;
#endif
}

void guard(uint32_t now) {
  if (!motor::busy() || checkStep()) return;
  motor::stop(g_message);
  if (now - g_lastLog > 1000) {
    g_lastLog = now;
    LOGI("PROX", "motion stopped: %s", g_message);
  }
}

bool available() { return g_ready; }
bool fresh() { return g_ready && g_floor.fresh(millis()); }
int distanceMm() { return fresh() ? (int)g_floor.mm : -1; }
bool present() { return g_ready && g_trk.near && g_trk.fresh(millis()); }
bool obstacleAhead() { return g_ready && g_floor.risk(millis()) == surface::CLOSE; }
bool consumeArrived() { bool a = g_arrived; g_arrived = false; return a; }
bool consumeObstacleStop() { bool a = g_obstacleStop; g_obstacleStop = false; return a; }

void wakeBegin() { g_wake.begin(); }
void wakeEnd() { g_wake.end(); }
bool wakeConfirmed() { return g_ready && g_wake.confirmed; }

uint32_t readCount() { return g_reads; }
uint32_t errorCount() { return g_errors; }

void printTo(Print& p) {
  if (!g_ready) { p.println(g_fault); return; }
  const char* why = manualBlock();
  p.printf("[PROX] floor=%d mm, stop below %d or above %d mm, drive=%s\n", floorMm(), minMm(), maxMm(), why ? why : "ready");
  int d = distanceMm();
  if (d < 0) p.printf("[PROX] no fresh reading (reads=%lu errors=%lu)\n", (unsigned long)g_reads, (unsigned long)g_errors);
  else if (!floorMode() && d >= PROX_FAR_MM) p.printf("[PROX] nothing in range | present=%d obstacle=%d reads=%lu errors=%lu\n", present(), obstacleAhead(), (unsigned long)g_reads, (unsigned long)g_errors);
  else p.printf("[PROX] %d mm | present=%d obstacle=%d reads=%lu errors=%lu\n", d, present(), obstacleAhead(), (unsigned long)g_reads, (unsigned long)g_errors);
}

}  // namespace proximity
