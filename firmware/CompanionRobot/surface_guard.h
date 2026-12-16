#pragma once
#include <stdint.h>

// Down-facing VL53L0X. All distances are along the beam, not vertical heights.
namespace surface {
constexpr uint32_t MAX_AGE_MS = 180;
constexpr int CAL_COUNT = 20;
constexpr int RECOVER_COUNT = 5;
constexpr int MIN_MM=90, MAX_MM=220;
constexpr int MANUAL_MIN_MM=20, MANUAL_MAX_MM=1000;
enum Risk { CLEAR, DROP, CLOSE, LOST, UNSET, CALIBRATING, UNSTABLE, LOCKED };
inline Risk classify(int mm) { return mm<MIN_MM ? CLOSE : mm>MAX_MM ? DROP : CLEAR; }
inline const char* label(Risk r) {
  switch (r) {
    case DROP: return "Possible edge";
    case CLOSE: return "Obstacle ahead";
    case LOST: return "No ground return";
    case UNSET: return "Calibrate floor";
    case CALIBRATING: return "Sampling floor";
    case UNSTABLE: return "Calibration failed";
    case LOCKED: return "Check and unlock";
    default: return nullptr;
  }
}
inline bool complete(uint8_t status,uint16_t raw,uint16_t maxMm) {
  // RESULT_RANGE_STATUS bits 6:3, VL53L0X device code 11 = range complete.
  return ((status >> 3) & 15) == 11 && raw > 0 && raw <= maxMm;
}
struct Guard {
  uint16_t base=0, mm=0, lo=0, hi=0;
  uint32_t at=0, since=0, sum=0;
  unsigned count=0, recovery=0;
  bool valid=false, sampling=false, failed=false, latched=false;
  Risk last=CLEAR;
  bool edgeOn=true, closeOn=true, floorMode=false;
  // The absolute limits remain the installation envelope. On a desk, an
  // unexpected change relative to the beam's own baseline also stops travel.
  int lower() const {
    int bound=int(base)-recoveryBand();
    return !floorMode && bound>MIN_MM ? bound : MIN_MM;
  }
  int upper() const {
    int bound=int(base)+recoveryBand();
    return !floorMode && base && bound<MAX_MM ? bound : MAX_MM;
  }
  Risk activeHazard() const {
    const Risk r=mm<lower() ? CLOSE : mm>upper() ? DROP : CLEAR;
    if ((r==DROP && !edgeOn) || (r==CLOSE && !closeOn)) return CLEAR;
    return r;
  }
  bool fresh(uint32_t now) const { return valid && uint32_t(now-at)<=MAX_AGE_MS; }
  int recoveryBand() const {
    int t=(base*15+99)/100;
    return t<12 ? 12 : t>35 ? 35 : t;
  }
  void calibrate(uint32_t now) {
    const bool edge=edgeOn, obstacle=closeOn, ground=floorMode;
    *this=Guard();
    edgeOn=edge; closeOn=obstacle; floorMode=ground;
    sampling=true;
    since=now;
  }
  void trip(Risk why) {
    recovery=0;
    latched=true;
    last=why;
  }
  void tick(uint32_t now) {
    if (sampling && (uint32_t(now-since)>5000 || (count && !fresh(now)))) {
      failed=true;
      sampling=false;
    }
    if (base && !fresh(now) && (!latched || last==LOST)) trip(LOST);
  }
  void feed(uint32_t now,bool ok,uint16_t sample) {
    tick(now);
    valid=ok;
    mm=sample;
    at=now;
    if (sampling) {
      if (!ok || classify(sample)!=CLEAR) { sampling=false; failed=true; return; }
      if (!count || sample<lo) lo=sample;
      if (!count || sample>hi) hi=sample;
      if (hi-lo>12) { sampling=false; failed=true; return; }
      sum+=sample;
      if (++count==CAL_COUNT) {
        base=(sum+CAL_COUNT/2)/CAL_COUNT;
        sampling=false;
        // Successful stationary sampling permits manual control only.
        latched=false;
      }
      return;
    }
    if (!base) return;
    if (!ok) { if (!latched || last==LOST) trip(LOST); return; }
    const int delta=int(mm)-int(base), t=recoveryBand();
    const Risk hazard=activeHazard();
    if (hazard!=CLEAR) trip(hazard);
    else if (delta<=t/2 && delta>=-t/2) {
      if (recovery<RECOVER_COUNT) ++recovery;
      // A recovered sample never resumes a cancelled session. Real drops and
      // obstacles still require manual acknowledgement after a stable return.
      if (last==LOST && recovery>=RECOVER_COUNT) latched=false;
    } else recovery=0;
  }
  bool canUnlock(uint32_t now) const {
    return base && latched && fresh(now) && recovery>=RECOVER_COUNT;
  }
  bool unlock(uint32_t now) {
    if (!canUnlock(now)) return false;
    latched=false;
    return true;
  }
  // Only held manual drive on a level floor uses the absolute range.
  // Preserve the separate desk/autonomy baseline, including any latched hazard.
  Risk manualRisk(uint32_t now) const {
    if (!floorMode) return risk(now);
    if (!fresh(now)) return LOST;
    return mm<MANUAL_MIN_MM ? CLOSE : mm>MANUAL_MAX_MM ? DROP : CLEAR;
  }
  Risk risk(uint32_t now) const {
    if (sampling) return CALIBRATING;
    if (failed) return UNSTABLE;
    if (!base) return UNSET;
    if (!fresh(now)) return LOST;
    const Risk hazard=activeHazard();
    if (hazard!=CLEAR) return hazard;
    return latched ? LOCKED : CLEAR;
  }
};
}
