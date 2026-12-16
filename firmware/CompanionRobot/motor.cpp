#include "motor.h"
#include "surface_guard.h"
#include "config.h"
#include "pins.h"
#include "eventlog.h"
#include "audio.h"
#include <driver/gpio.h>
#include <esp_timer.h>

namespace motor {

static portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;
static const Step* g_seq = nullptr;
static Step g_single;
// A prepared session cannot move until the first live, ordered pulse.
struct Remote {
  uint32_t id, seq, start, last, next;
  int a,b;
  bool explore;
  unsigned hops;
};
static Remote rc{};
static bool (*autonomyCheck)() = nullptr;
void setAutonomyCheck(bool (*check)()) { autonomyCheck=check; }
bool remoteActive(){return rc.id != 0;}
bool steer(uint32_t id,int a,int b) {
  if(!id || id!=rc.id || rc.explore || a < -1 || a > 1 || b < -1 || b > 1 || (!a && !b)) return false;
  rc.a=a; rc.b=b; // Only a subsequent ordered pulse may apply the change.
  return true;
}
static bool g_manualOnly=false;
static bool parked=false;
void setStay(bool enabled) {
  parked=enabled;
  if(enabled) stop("stay");
}
bool stay(){return parked;}
void manualOnly(bool enabled) {
  stop("guard settings changed");
  g_manualOnly=enabled;
}
static constexpr uint32_t LINK_MS=350;
static bool expired(uint32_t now) {
  return now-rc.last>=LINK_MS || now-rc.start>=30000;
}
bool exploring(){return rc.id && rc.explore;}
static int g_len = 0, g_pos = 0;
static uint32_t g_stepAt = 0, g_seqStart = 0;
static int8_t g_outA = 0, g_outB = 0;          // what is on the pins now (after inversion)
static bool g_deadTime = false;
static uint32_t g_deadAt = 0, g_deadWait = 0;
// direction each channel last ran in, and when it stopped (for the reversal rest)
static int8_t g_lastA = 0, g_lastB = 0;
static uint32_t g_offAtA = 0, g_offAtB = 0;
static bool g_invA = false, g_invB = false;
static char g_name[24] = "idle";            // copied: callers may pass a temporary String buffer
static const char* g_stopReason = "boot";
static volatile uint32_t g_wdTrips = 0;
static volatile bool g_wdPending = false;
static esp_timer_handle_t g_wd = nullptr;
// Power: speaker + motors together pull the 5 V rail below the brownout level (measured 2026-12-11:
// speaker alone at 55% and motors alone both OK, phrase + sway together reset the board).
// So speech has priority: a motion pauses (all pins LOW) while audio plays and resumes after it.
static bool g_paused = false;
static uint32_t g_pauseAt = 0, g_quietSince = 0;
static bool g_wasSpeaking = false;

static const int PINS[4] = {PIN_M1A, PIN_M1B, PIN_M2A, PIN_M2B};

// Soft start (brownout fix, 2026-12-11: touch -> sway still reset the board on battery).
// Each input is a LEDC PWM output. A channel that starts from rest begins at MOTOR_DUTY_START_PCT
// and rises to MOTOR_DUTY_MAX_PCT over MOTOR_SOFTSTART_MS, so the start-up current is much smaller.
static bool g_pwm = false;                     // LEDC attached to all four pins
static uint32_t g_startA = 0, g_startB = 0;    // millis() when each channel started from rest
static uint8_t g_dutyA = 0, g_dutyB = 0;       // duty now on the active input (0..255)

static inline uint8_t pctToDuty(int pct) { return (uint8_t)(constrain(pct, 0, 100) * 255 / 100); }

static uint8_t rampDuty(uint32_t since, uint32_t now) {
  uint32_t t = now - since;
  if (t >= MOTOR_SOFTSTART_MS) return pctToDuty(MOTOR_DUTY_MAX_PCT);
  int pct = MOTOR_DUTY_START_PCT + (int)((MOTOR_DUTY_MAX_PCT - MOTOR_DUTY_START_PCT) * t / MOTOR_SOFTSTART_MS);
  return pctToDuty(pct);
}

static inline void pinOut(int pin, uint8_t duty) {
  if (g_pwm) ledcWrite(pin, duty);
  else gpio_set_level((gpio_num_t)pin, duty > 0);
}

static inline void allLow() {
  for (int p : PINS) {
    if (g_pwm) ledcWrite(p, 0);
    gpio_set_level((gpio_num_t)p, 0);
  }
}

static void driveChannel(int pinFwd, int pinRev, int8_t dir, uint8_t duty) {
  pinOut(dir > 0 ? pinRev : pinFwd, 0);        // the other input LOW first: never both HIGH
  pinOut(dir > 0 ? pinFwd : pinRev, dir ? duty : 0);
}

// a, b already inverted. Never drives both inputs of one channel HIGH.
static void writeOutputs(int8_t a, int8_t b) {
  uint32_t now = millis();
  if (a != 0 && g_outA != a) g_startA = now;   // started from rest (reversals always pass through 0)
  if (b != 0 && g_outB != b) g_startB = now;
  g_dutyA = a ? rampDuty(g_startA, now) : 0;
  g_dutyB = b ? rampDuty(g_startB, now) : 0;
  driveChannel(PIN_M1A, PIN_M1B, a, g_dutyA);
  driveChannel(PIN_M2A, PIN_M2B, b, g_dutyB);
  if (g_outA != 0 && a == 0) g_offAtA = now;
  if (g_outB != 0 && b == 0) g_offAtB = now;
  if (a != 0) g_lastA = a;
  if (b != 0) g_lastB = b;
  g_outA = a;
  g_outB = b;
}

static void IRAM_ATTR watchdogFired(void*) {
  allLow();
  g_wdTrips++;
  g_wdPending = true;
}

static void armWatchdog(uint32_t ms) {
  if (!g_wd) return;
  esp_timer_stop(g_wd);
  esp_timer_start_once(g_wd, (uint64_t)(ms + 250) * 1000ULL);
}

static void disarmWatchdog() {
  if (g_wd) esp_timer_stop(g_wd);
}

void begin() {
  for (int p : PINS) {
    pinMode(p, OUTPUT);
    // input+output so gpio_get_level() reads the real pad level (diagnostics)
    gpio_set_direction((gpio_num_t)p, GPIO_MODE_INPUT_OUTPUT);
    gpio_set_level((gpio_num_t)p, 0);
  }
  g_pwm = true;
  for (int p : PINS) {
    if (!ledcAttach(p, MOTOR_PWM_HZ, 8)) { g_pwm = false; break; }
    ledcWrite(p, 0);
    gpio_input_enable((gpio_num_t)p);          // keep pad read-back for diagnostics
  }
  if (!g_pwm) {
    for (int p : PINS) { ledcDetach(p); pinMode(p, OUTPUT); gpio_set_level((gpio_num_t)p, 0); }
    LOGE("MOTOR", "PWM not available: motors run without soft start");
  }
  esp_timer_create_args_t args = {};
  args.callback = &watchdogFired;
  args.name = "motor_wd";
  args.dispatch_method = ESP_TIMER_TASK;
  if (esp_timer_create(&args, &g_wd) != ESP_OK) {
    g_wd = nullptr;
    LOGE("MOTOR", "watchdog timer could not be created");
  }
}

void setInvert(bool a, bool b) {
  stop("invert changed");
  g_invA = a;
  g_invB = b;
}

void stop(const char* why) {
  portENTER_CRITICAL(&g_mux);
  rc={};
  if(g_outA) g_offAtA=millis();
  if(g_outB) g_offAtB=millis();
  allLow();
  g_outA = g_outB = 0;
  g_dutyA = g_dutyB = 0;
  g_seq = nullptr;
  g_len = g_pos = 0;
  g_deadTime = false;
  g_paused = false;
  strlcpy(g_name, "idle", sizeof(g_name));
  g_stopReason = why;
  portEXIT_CRITICAL(&g_mux);
  disarmWatchdog();
}

// How long a channel must still rest before it may run in direction `want`.
// Measured 2026-12-11: reversing while the wheel is still turning (sway: 180 ms one way, 100 ms coast,
// then the other way) draws enough current to trigger the ESP32 brownout reset, with or without sound.
// One direction from rest was fine. So a reversal waits until the wheel has had MOTOR_DEAD_TIME_MS off.
static uint32_t restNeeded(int8_t cur, int8_t last, uint32_t offAt, int8_t want, uint32_t now) {
  if (want == 0) return 0;
  if (cur != 0) return cur != want ? MOTOR_DEAD_TIME_MS : 0;          // direct reversal
  if (last == 0 || last == want) return 0;                             // same way as before: no rest
  uint32_t off = now - offAt;
  return off < MOTOR_DEAD_TIME_MS ? MOTOR_DEAD_TIME_MS - off : 0;
}

// Apply logical step (before inversion). Inserts the rest if a channel reverses.
static void applyStep(const Step& s, uint32_t now) {
  int8_t a = g_invA ? -s.a : s.a;
  int8_t b = g_invB ? -s.b : s.b;
  uint32_t wA = restNeeded(g_outA, g_lastA, g_offAtA, a, now);
  uint32_t wB = restNeeded(g_outB, g_lastB, g_offAtB, b, now);
  if (wA || wB) {
    writeOutputs(wA ? 0 : (g_outA == a ? a : 0), wB ? 0 : (g_outB == b ? b : 0));
    g_deadTime = true;
    g_deadAt = now;
    g_deadWait = wA > wB ? wA : wB;
    return;
  }
  writeOutputs(a, b);
}

static bool (*g_check)() = nullptr;
static uint32_t (*g_sample)() = nullptr;
static uint32_t g_leaseSample = 0;
void setMotionCheck(bool (*check)(), uint32_t (*sample)()) {
  g_check = check;
  g_sample = sample;
}
bool drivingForward() { return g_seq && (g_seq[g_pos].a + g_seq[g_pos].b > 0); }

static bool motionOK() {
  if (!g_seq) return true;
  if (!g_check || !g_sample) {
#ifdef ARDUINO_ARCH_ESP32
    return false;
#else
    return true;  // isolated host tests without the board
#endif
  }
  return g_pwm && g_wd && !g_wdPending && g_check();
}

// On a slow HTTP/I2C cycle the ESP timer cuts power when the current sample expires.
// Refresh only on a NEW measurement, never by repeating the last distance.
static bool lease(bool force) {
  if (!g_sample) return true;
#if LASER_GUARD
  const uint32_t sample = g_sample();
#else
  const uint32_t sample = millis();                 // no range sensor: the lease is renewed by the main loop itself
#endif
  if (!force && sample == g_leaseSample) return true;
  const uint32_t age = millis() - sample;
  if (age >= surface::MAX_AGE_MS || !g_wd || g_wdPending) return false;
  g_leaseSample = sample;
  esp_timer_stop(g_wd);
  uint32_t remaining=surface::MAX_AGE_MS-age;
  if(rc.id) {
    const uint32_t now=millis();
    if(expired(now)) return false;
    const uint32_t link=LINK_MS-(now-rc.last);
    if(link<remaining) remaining=link;
    const uint32_t total=30000-(now-rc.start);
    if(total<remaining) remaining=total;

  }
  return esp_timer_start_once(g_wd, uint64_t(remaining)*1000) == ESP_OK;
}

static void startAt(int pos, uint32_t now) {
  g_pos = pos;
  if (!motionOK()) { stop("surface guard"); return; }
  g_stepAt = now;
  uint32_t ms = g_seq[pos].ms;
  if (ms > MOTOR_MAX_RUN_MS) ms = MOTOR_MAX_RUN_MS;
  if (g_sample) {
    if (!lease(true)) { stop("range watchdog"); return; }
  } else armWatchdog(ms + MOTOR_DEAD_TIME_MS);
  applyStep(g_seq[pos], now);
}

static bool speaking() { return audio::isPlaying() || audio::streamActive(); }

// true while the motors must stay off because sound is playing (or just stopped)
static uint32_t g_soundOkUntil = 0;
void allowWithSound(uint32_t ms) { g_soundOkUntil = millis() + ms; }

static bool holdForAudio(uint32_t now) {
#if MOTOR_PAUSE_WHILE_AUDIO
  if (g_soundOkUntil && int32_t(now - g_soundOkUntil) < 0) return false;   // alarm: move while the sound plays
  bool sp = speaking();
  if (sp) { g_wasSpeaking = true; return true; }
  if (g_wasSpeaking) { g_wasSpeaking = false; g_quietSince = now; }
  return g_quietSince && (now - g_quietSince < MOTOR_RESUME_AFTER_AUDIO_MS);
#else
  (void)now;
  return false;
#endif
}

static void pauseNow(uint32_t now) {
  portENTER_CRITICAL(&g_mux);
  allLow();
  g_outA = g_outB = 0;
  g_deadTime = false;
  g_paused = true;
  g_pauseAt = now;
  portEXIT_CRITICAL(&g_mux);
  disarmWatchdog();
  LOGI("MOTOR", "'%s' paused while sound plays (protects the power supply)", g_name);
}

void play(const Step* steps, int n, const char* name) {
  if (parked || g_manualOnly || !steps || n <= 0 || rc.id) return;
  uint32_t now = millis();
  portENTER_CRITICAL(&g_mux);
  rc={}; // external commands revoke any outstanding remote ticket
  g_seq = steps;
  g_len = n;
  g_seqStart = now;
  strlcpy(g_name, name ? name : "?", sizeof(g_name));
  g_deadTime = false;
  g_paused = false;
  g_pos = 0;
  portEXIT_CRITICAL(&g_mux);
  if (!motionOK()) { stop("surface guard"); return; }
  if (holdForAudio(now) && g_check) { stop("audio active"); return; }
  if (holdForAudio(now)) pauseNow(now);
  else startAt(0, now);
}

void run(int a, int b, uint32_t ms, const char* name) {
  if (rc.id || g_manualOnly) return;
  if (ms > MOTOR_MAX_RUN_MS) ms = MOTOR_MAX_RUN_MS;
  g_single = {(int8_t)constrain(a, -1, 1), (int8_t)constrain(b, -1, 1), (uint16_t)ms};
  play(&g_single, 1, name);
}

bool prepare(uint32_t id,int a,int b,bool explore) {
  if(parked || (explore && (g_manualOnly || !autonomyCheck || !autonomyCheck())) || !id || rc.id || busy() || !g_pwm || !g_check || !g_sample || !g_wd ||
     g_wdPending || holdForAudio(millis())) return false;
  uint32_t now=millis();
  // Select the same policy for prepare, pulse, and the running watchdog.
  // No output is energised until a matching pulse arrives.
  rc={id,0,now,now,300,a,b,explore,0};
  if (!g_check()) { rc={}; return false; }
  return true;
}
void release(uint32_t id) {
  if(id && rc.id==id) stop("remote released");
}
bool pulse(uint32_t id,uint32_t seq,bool idle) {
  uint32_t now=millis();
  if(!id || id!=rc.id) return false;
  if(seq!=rc.seq+1 || expired(now) || !g_check() || g_wdPending ||
      holdForAudio(now) || (rc.explore && !idle)) {
    stop("remote cancelled");
    return false;
  }
  rc.last=now;
  rc.seq=seq;
  if(rc.explore) {
    if(!autonomyCheck || !autonomyCheck()) {stop("floor check required");return false;}
    if(busy() || now-rc.start<rc.next) return true;
    if(rc.hops>=3) {stop("walk complete");return false;}
    ++rc.hops;
    rc.next=now-rc.start+2500+(esp_random()%2000);
  } else if(busy()) {
    // Refresh without restarting PWM. Only changed directions need dead time.
    if(g_single.a!=rc.a || g_single.b!=rc.b) {
      g_single.a=int8_t(rc.a); g_single.b=int8_t(rc.b);
      g_deadTime=false;
      applyStep(g_single,now);
    }
    g_stepAt=now;
    g_seqStart=now;
    if(!lease(true)){stop("lease failed");return false;}
    return true;
  }
  const bool turn=rc.explore && rc.hops==2;
  g_single={int8_t(turn?-1:rc.a),int8_t(rc.b),uint16_t(rc.explore?110:LINK_MS)};
  g_seq=&g_single;
  g_len=1;
  g_seqStart=now;
  strlcpy(g_name,rc.explore?"exploring":"remote",sizeof(g_name));
  startAt(0,now);
  return busy();
}

bool catchHop() {
  if (parked || rc.id || busy() || g_manualOnly || !autonomyCheck || !autonomyCheck() ||
      !g_pwm || !g_wd || g_wdPending || holdForAudio(millis())) return false;
  // Avoid reverse travel into the blind area. Leave audio and rail recovery
  // interlocks intact. A failed start is discarded, never queued.
  const unsigned choice=esp_random()%3;
  run(choice==0?0:1,choice==1?0:1,90+esp_random()%61,"catch");
  return busy();
}

void update(uint32_t now) {
  if(rc.id && (expired(now) || !g_check() || speaking())) stop("link or floor lost");
  if (g_wdPending) {
    g_wdPending = false;
    stop("watchdog");
    LOGE("MOTOR", "watchdog stopped the motors (main loop was blocked)");
    return;
  }
  if(exploring() && g_seq && !g_deadTime && now-g_stepAt>=110 && motionOK()) {
    writeOutputs(0,0);
    g_seq=nullptr;
    g_len=0;
    strlcpy(g_name,"idle",sizeof(g_name));
    disarmWatchdog();
  }
  if (!motionOK()) { stop("surface guard"); return; }
  if (g_seq && !g_paused && !lease(false)) { stop("range watchdog"); return; }
  if (g_outA || g_outB) {                          // soft start: raise the duty while ramping
    uint8_t da = g_outA ? rampDuty(g_startA, now) : 0, db = g_outB ? rampDuty(g_startB, now) : 0;
    if (da != g_dutyA) { g_dutyA = da; driveChannel(PIN_M1A, PIN_M1B, g_outA, da); }
    if (db != g_dutyB) { g_dutyB = db; driveChannel(PIN_M2A, PIN_M2B, g_outB, db); }
  }
  bool hold = holdForAudio(now);                  // always called so the quiet timer stays current
  if (!g_seq) return;
  if (hold) {
    if (g_check) { stop("audio active"); return; }
    if (!g_paused) pauseNow(now);
    else if (now - g_pauseAt > MOTOR_MAX_PAUSE_MS) {
      stop("sound too long");
      LOGI("MOTOR", "motion dropped: sound played longer than %d ms", MOTOR_MAX_PAUSE_MS);
    }
    return;
  }
  if (g_paused) {                                  // sound finished: continue the current step from its start
    g_paused = false;
    g_seqStart += now - g_pauseAt;                 // time spent paused does not count against the limit
    LOGI("MOTOR", "'%s' resumed", g_name);
    startAt(g_pos, now);
    return;
  }
  if (now - g_seqStart > MOTOR_MAX_SEQUENCE_MS) {
    stop("sequence time limit");
    LOGE("MOTOR", "sequence exceeded %d ms, forced stop", MOTOR_MAX_SEQUENCE_MS);
    return;
  }
  if (g_deadTime) {
    if (now - g_deadAt < g_deadWait) return;
    g_deadTime = false;
    g_stepAt = now;                                 // the step's run time starts after the dead time
    const Step& s = g_seq[g_pos];
    writeOutputs(g_invA ? -s.a : s.a, g_invB ? -s.b : s.b);
    return;
  }
  uint32_t ms = g_seq[g_pos].ms;
  if (ms > MOTOR_MAX_RUN_MS) ms = MOTOR_MAX_RUN_MS;
  if (now - g_stepAt < ms) return;
  if (g_pos + 1 >= g_len) {
    stop("finished");
    return;
  }
  startAt(g_pos + 1, now);
}

bool busy() { return g_seq != nullptr; }

const char* currentName() { return g_name; }
const char* lastStopReason() { return g_stopReason; }
uint32_t watchdogTrips() { return g_wdTrips; }

void printPins(Print& p) {
  int lv[4];
  for (int i = 0; i < 4; i++) lv[i] = gpio_get_level((gpio_num_t)PINS[i]);
  p.printf("[MOTOR] pwm=%s duty A=%u B=%u (max %d%%, soft start %d ms)\n", g_pwm ? "on" : "OFF", g_dutyA, g_dutyB,
           MOTOR_DUTY_MAX_PCT, MOTOR_SOFTSTART_MS);
  p.printf("[MOTOR] commanded A=%+d B=%+d | pads IN1(GPIO13)=%d IN2(GPIO12)=%d IN3(GPIO11)=%d IN4(GPIO10)=%d | inv A=%d B=%d\n",
           g_outA, g_outB, lv[0], lv[1], lv[2], lv[3], g_invA, g_invB);
}

// ---------------------------------------------------------------- choreography
// a/b: +1 forward, -1 reverse. Turning = motors in opposite directions.
static const Step S_FORWARD[] = {{1, 1, 700}};
static const Step S_BACKWARD[] = {{-1, -1, 700}};
static const Step S_LEFT[] = {{-1, 1, 350}};
static const Step S_RIGHT[] = {{1, -1, 350}};
static const Step S_WIGGLE[] = {{-1, 1, 200}, {0, 0, 120}, {1, -1, 400}, {0, 0, 120}, {-1, 1, 200}};
static const Step S_SWAY[] = {{1, -1, 180}, {0, 0, 100}, {-1, 1, 180}, {0, 0, 100}, {1, -1, 180}, {0, 0, 100}, {-1, 1, 180}};
static const Step S_EXCITED[] = {{1, -1, 150}, {-1, 1, 150}, {1, -1, 150}, {-1, 1, 150}, {0, 0, 150},
                                 {1, 1, 200}, {-1, -1, 200}};
static const Step S_ALARM[] = {{1, -1, 250}, {0, 0, 80}, {-1, 1, 250}, {0, 0, 80}, {1, -1, 250}, {0, 0, 80}, {-1, 1, 250}};
static const Step S_SHIVER[] = {{1, -1, 60}, {-1, 1, 60}, {1, -1, 60}, {-1, 1, 60}, {1, -1, 60}, {-1, 1, 60}};
static const Step S_NOD[] = {{1, 1, 150}, {0, 0, 100}, {-1, -1, 150}};

#define PLAYS(arr, nm) play(arr, sizeof(arr) / sizeof(arr[0]), nm)

void motion(Motion m) {
  if (autonomyCheck && !autonomyCheck()) return;
  switch (m) {
    case FORWARD: PLAYS(S_FORWARD, "forward"); break;
    case BACKWARD: PLAYS(S_BACKWARD, "backward"); break;
    case TURN_LEFT: PLAYS(S_LEFT, "turn left"); break;
    case TURN_RIGHT: PLAYS(S_RIGHT, "turn right"); break;
    case WIGGLE: PLAYS(S_WIGGLE, "wiggle"); break;
    case HAPPY_SWAY: PLAYS(S_SWAY, "happy sway"); break;
    case EXCITED: PLAYS(S_EXCITED, "excited"); break;
    case ALARM_SHAKE: PLAYS(S_ALARM, "alarm shake"); break;
    case SHIVER: PLAYS(S_SHIVER, "shiver"); break;
    case NOD: PLAYS(S_NOD, "nod"); break;
  }
}

const char* motionName(Motion m) {
  static const char* n[] = {"forward", "backward", "left", "right", "wiggle", "sway", "excited", "alarm", "shiver", "nod"};
  return (unsigned)m < sizeof(n) / sizeof(n[0]) ? n[m] : "?";
}

}  // namespace motor

