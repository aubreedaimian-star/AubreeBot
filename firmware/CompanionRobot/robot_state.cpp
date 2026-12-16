#include "robot_state.h"
#include "config.h"
#include "display.h"
#include "motor.h"
#include "audio.h"
#include "sounds.h"
#include "voice_client.h"
#include "alarm.h"
#include "environment.h"
#include "settings.h"
#include "eventlog.h"
#include "insight.h"
#include "wakelog.h"
#include "netclient.h"
#include <time.h>
#include "switchbot.h"
#include "proximity.h"
#include "proximity_logic.h"
#include "proactive.h"
#include "heater_node.h"
#include "personality.h"

namespace robot {

static State g_state = BOOTING;
static uint32_t g_since = 0, g_holdUntil = 0, g_lastInteraction = 0;
static uint32_t g_alarmTick = 0, g_alarmShake = 0, g_lastInfo = 0;
static bool g_infoShown = false;
static display::Expr g_overrideExpr = display::IDLE;
static uint32_t g_overrideUntil = 0;

static const uint32_t IDLE_TO_SLEEP_MS = 180000;
// environment conversation (see insight.h)
static uint32_t g_askUntil = 0, g_pendingAt = 0;
static insight::Event g_pending = insight::E_NONE;     // heater verdict waiting for someone to hear it
static const uint32_t PENDING_KEEP_MS = 2UL * 3600000UL; // a preheat verdict survives until morning

const char* stateName(State s) {
  static const char* n[] = {"BOOTING", "IDLE", "HAPPY", "LISTENING", "THINKING", "SPEAKING",
                            "SLEEPING", "SURPRISED", "SHY", "COLD", "ALARM", "ERROR"};
  return (unsigned)s < 12 ? n[s] : "?";
}

State state() { return g_state; }
uint32_t lastInteractionMs() { return g_lastInteraction; }

// The face that belongs to a state (also used to hand the display back when a personality overlay ends).
static void showStateFace(State s) {
  switch (s) {
    case BOOTING: display::setExpr(display::BOOT); break;
    case IDLE: display::setExpr(display::GENTLE); break;
    case HAPPY: display::setExpr(display::HAPPY); break;
    case LISTENING: display::setExpr(display::LISTENING); break;
    case THINKING: display::setExpr(display::THINKING); break;
    case SPEAKING: display::setExpr(display::SPEAKING); break;
    case SLEEPING: display::setExpr(display::SLEEPING); break;
    case SURPRISED: display::setExpr(display::SURPRISED); break;
    case SHY: display::setExpr(display::SHY); break;
    case COLD: display::setExpr(display::COLD); break;
    case ALARM: display::setExpr(display::ALARM); break;
    case ERROR: display::setExpr(display::ERROR); break;
  }
}

static void enter(State s, uint32_t holdMs = 0) {
  if (s != g_state) LOGI("STATE", "%s -> %s", stateName(g_state), stateName(s));
  g_infoShown = false;
  g_state = s;
  g_since = millis();
  g_holdUntil = holdMs ? g_since + holdMs : 0;
  g_overrideUntil = 0;
  personality::cancel();                 // a state change owns the display: no personality overlay survives it
  showStateFace(s);
}

// What the personality layer needs to know: may a cute face appear right now, and where?
static persona::Ctx pctx() {
  if (g_overrideUntil) return persona::C_BLOCKED;           // web face, heater verdict or remark owns the display
  switch (g_state) {
    case IDLE: return g_infoShown ? persona::C_BLOCKED : persona::C_IDLE;
    case HAPPY: return persona::C_HAPPY;
    case SLEEPING: return persona::C_SLEEPING;
    case ALARM: return persona::C_ALARM;
    case ERROR: return persona::C_ERROR;
    default: return persona::C_BLOCKED;                    // booting, voice turn, surprised, shy, cold
  }
}

static bool voiceActive() { return g_state == LISTENING || g_state == THINKING || g_state == SPEAKING; }

void begin() {
  insight::begin();
  personality::begin();
  wakelog::begin();
  enter(BOOTING, 1500);
  g_lastInteraction = millis();
}

static void alarmVolume(bool on);

void emergencyStop(const char* source) {
  motor::stop("emergency stop");
  voice::cancel();
  audio::stopPlayback();
  wakelog::gaveUp("emergency");
  alarm_clock::finish();
  proximity::wakeEnd();
  alarmVolume(false);
  LOGI("STATE", "EMERGENCY STOP from %s", source);
  enter(IDLE);
  display::caption("STOPPED", 3000);
}

void showError(const char* caption, uint32_t ms) {
  enter(ERROR, ms);
  display::caption(caption, ms);
}

void wake() {
  if (alarm_clock::ringing()) return;
  g_lastInteraction = millis();
  enter(HAPPY, 2500);
  display::setExpr(display::WAKING);
  // Tamagotchi rule: ignore it for long enough and it gets sarcastic
  sounds::Phrase p = insight::status().bond < BOND_LONELY_BELOW ? sounds::LONELY : sounds::HELLO;
  sounds::phrase(p);
  display::caption(sounds::text(p), 2500);
  personality::event(personality::EV_WAKE, pctx(), millis(), nullptr, 2500);
}

void sleep() {
  if (alarm_clock::ringing()) return;
  motor::stop("sleep");
  voice::cancel();
  enter(SLEEPING);
  sounds::phrase(sounds::DREAMS);
}

void happy(bool withMotion) {
  g_lastInteraction = millis();
  enter(HAPPY, 3000);
  insight::onPet(6);
  static uint8_t n = 0;
  sounds::Phrase p = (insight::status().bond > 70 && (++n % 3 == 0)) ? sounds::PET_MORE : sounds::TICKLE;
  sounds::phrase(p);
  display::caption(sounds::text(p), 2000);
  if (withMotion) motor::motion(motor::HAPPY_SWAY);
}

// ---------------------------------------------------------------- alarm escalation
// Every snooze makes the next ring louder and ruder. The normal volume comes back when the alarm ends.
static int g_volBeforeAlarm = -1;

static float roomTemp() { env::Reading r = env::read(); return r.valid ? r.tempC : NAN; }
static uint32_t epochNow() { return net::timeValid() ? (uint32_t)time(nullptr) : 0; }

// "I'm up": log the morning and tell her how it went (with the savage commentary on the OLED)
static bool morningReport(const char* how) {
  if (!alarm_clock::isTest() && epochNow()) wakelog::gotUp(epochNow(), alarm_clock::snoozeCount(), roomTemp(), how);
  if (wakelog::count() == 0 || wakelog::sessionOpen()) return false;
  wakelog::Morning m = wakelog::get(0);
  if (alarm_clock::isTest() || m.minutesToUp == 0xFFFF) return false;
  char c[40];
  snprintf(c, sizeof(c), "Up in %u min, %u snooze%s", m.minutesToUp, m.snoozes, m.snoozes == 1 ? "" : "s");
  display::caption(c, 6000);
  return true;
}

static void alarmVolume(bool on) {
  if (on) {
    if (g_volBeforeAlarm < 0) g_volBeforeAlarm = audio::volume();
    int v = g_volBeforeAlarm + ALARM_VOLUME_STEP * alarm_clock::snoozeCount();
    audio::setVolume(v > AUDIO_VOLUME_MAX ? AUDIO_VOLUME_MAX : v);
  } else if (g_volBeforeAlarm >= 0) {
    audio::setVolume(g_volBeforeAlarm);
    g_volBeforeAlarm = -1;
  }
}

// The alarm ends because she is up: touch long-press, or (optional) she walked up to the robot.
static void stopAlarmGotUp(const char* how) {
  uint8_t snoozesUsed = alarm_clock::snoozeCount();   // stopRinging() resets it
  bool reported = morningReport(how);        // before stopRinging(): it resets the snooze count
  alarm_clock::finish();
  audio::stopPlayback();
  proximity::wakeEnd();
  alarmVolume(false);
  motor::stop("alarm off");
  enter(HAPPY, 3000);
  display::setExpr(display::EXCITED);
  sounds::phrase(sounds::MORNING);
  if (!reported) display::caption(sounds::text(sounds::MORNING), 3000);
  personality::event(personality::EV_GOT_UP, pctx(), millis(), nullptr, snoozesUsed);
  LOGI("ALARM", "stopped: up (%s)", how);
}

static sounds::Phrase alarmLine() {
  switch (alarm_clock::snoozeCount()) {
    case 0: return sounds::WAKE_UP;
    case 1: return sounds::WAKE_UP_2;
    default: return sounds::WAKE_UP_3;
  }
}

void petFromApp() {
  insight::onPet(4);
  g_lastInteraction = millis();
  // only react when idle-ish: never interrupt the alarm, a conversation, or a sleeping robot
  if (g_state != IDLE && g_state != HAPPY) return;
  enter(HAPPY, 2500);
  sounds::Phrase p = insight::status().bond > 70 ? sounds::PET_MORE : sounds::TICKLE;
  sounds::phrase(p);
  display::caption(sounds::text(p), 2000);
  personality::event(personality::EV_PET_APP, pctx(), millis());
}

void excited() {
  g_lastInteraction = millis();
  enter(HAPPY, 3500);
  display::setExpr(display::EXCITED);
  insight::onPet(12);
  sounds::phrase(sounds::LOVE);
  display::caption(sounds::text(sounds::LOVE), 2500);
  motor::motion(motor::EXCITED);
}

bool startVoice() {
  if (g_state == ALARM) return false;
  g_lastInteraction = millis();
  motor::stop("voice");
  if (!voice::startConversation()) return false;
  enter(LISTENING);
  display::caption("Listening...", 2000);
  return true;
}

void onTouch(touch::Event e) {
  if (e == touch::NONE) return;
  g_lastInteraction = millis();
  LOGI("TOUCH", "%s in %s", touch::name(e), stateName(g_state));

  // alarm has priority: tap = snooze, long press = stop
  if (g_state == ALARM) {
    if (!alarm_clock::ringing()) return;
    if (e == touch::LONG_PRESS) {
      stopAlarmGotUp("long press");
    } else {
      uint8_t m = alarm_clock::locked() ? 5 : settings::get().snoozeMin;
      if (!alarm_clock::snooze(m)) {          // limit reached: keep ringing, louder
        audio::stopPlayback();
        sounds::phrase(sounds::NO_SNOOZE);
        display::caption("No more snoozes!", 3000);
        display::setExpr(display::ANGRY);
        personality::event(personality::EV_SNOOZE, pctx(), millis());   // 3rd press: annoyed
        return;
      }
      wakelog::noteSnooze(alarm_clock::snoozeCount());
      audio::stopPlayback();
      alarmVolume(false);
      motor::stop("snooze");
      enter(SLEEPING);
      sounds::phrase(sounds::SNOOZE);
      char c[32];
      snprintf(c, sizeof(c), "Snooze %um, %u left", m, alarm_clock::snoozesLeft());
      display::caption(c, 4000);
      personality::event(personality::EV_SNOOZE, pctx(), millis());   // 2nd press: playful anger
    }
    return;
  }
  if (g_state==SURPRISED && e!=touch::LONG_PRESS) return;
  // user interaction outranks a running voice turn: a tap cancels it
  if (voiceActive()) {
    if (e != touch::LONG_PRESS) {
      voice::cancel();
      enter(SURPRISED, 1500);
    }
    return;
  }
  // "it's freezing, double-tap me": the only way the robot ever offers to press the heater,
  // and the press still goes through every heater:: policy check
  static uint32_t lastAskTap = 0;
  const uint32_t tapNow = millis();
  const bool askOpen = g_askUntil && (int32_t)(tapNow - g_askUntil) < 0;
  // The spoken question says "double-tap": two taps within 1.5 s confirm (the old 3-tap MULTI_TAP still works too).
  const bool askConfirmed = askOpen && (e == touch::MULTI_TAP ||
                            (e == touch::TAP && lastAskTap && tapNow - lastAskTap <= 1500));
  if (askOpen && e == touch::TAP) lastAskTap = tapNow;
  if (askConfirmed) {
    lastAskTap = 0;
    g_askUntil = 0;
    heater::Decision d = heater::press("touch");
    if (d.allowed) {
      enter(HAPPY, 3000);
      display::setExpr(display::THINKING);
      display::caption("Heat requested. Checking...", 4000);
    } else {
      showError("Can't press heater", 3000);
      personality::event(personality::EV_TASK_FAILED, pctx(), millis(), "Heater: not allowed now", 3000);
      LOGI("ROBOT", "heater press refused: %s", d.reason);
    }
    return;
  }
  if (g_state == SLEEPING) {
    if (e == touch::LONG_PRESS) startVoice();
    else wake();
    return;
  }
  switch (e) {
    case touch::TAP: happy(true); personality::event(personality::EV_TAP, pctx(), millis()); break;
    case touch::MULTI_TAP: excited(); personality::event(personality::EV_TAP, pctx(), millis()); break;
    case touch::LONG_PRESS:
      if (!startVoice()) showError("Voice busy", 1500);
      break;
    default: break;
  }
}

bool setExpression(const char* name, String& err) {
  static const struct { const char* n; display::Expr e; } map[] = {
      {"idle", display::IDLE}, {"happy", display::HAPPY}, {"excited", display::EXCITED},
      {"sleepy", display::SLEEPY}, {"sleeping", display::SLEEPING}, {"surprised", display::SURPRISED},
      {"shy", display::SHY}, {"cold", display::COLD}, {"thinking", display::THINKING}, {"info", display::INFO},
      {"heating", display::HEATING}, {"target_ok", display::TARGET_OK}, {"wifi_connecting", display::WIFI_CONNECTING},
      {"wifi_ok", display::WIFI_OK}, {"gentle", display::GENTLE}, {"mischievous", display::MISCHIEVOUS},
      {"annoyed", display::ANNOYED}, {"bashful", display::BASHFUL}, {"curious", display::CURIOUS}, {"content", display::CONTENT},
      {"angry", display::ANGRY}, {"sad", display::SAD}, {"waking", display::WAKING}};
  if (g_state == ALARM) { err = "alarm is ringing"; return false; }
  if (strcasecmp(name, "low_battery") == 0 || strcasecmp(name, "charging") == 0) {
    err = "reserved: the robot has no battery or charger sensing, so this face is never shown";
    return false;
  }
  for (auto& m : map) {
    if (strcasecmp(name, m.n) == 0) {
      g_lastInteraction = millis();
      personality::cancel();                                   // the web test face wins over any behaviour overlay
      g_overrideExpr = m.e;
      uint32_t once = display::oneShotMs(m.e);                 // a play-once clip (waking) gives control back right after it ends
      g_overrideUntil = millis() + (once ? once + 200 : 5000);
      display::setExpr(m.e);
      return true;
    }
  }
  err = "unknown expression (idle, happy, excited, sleepy, sleeping, surprised, shy, cold, thinking, info, heating, target_ok, wifi_connecting, wifi_ok, curious, content, angry, sad, waking, gentle, mischievous, annoyed, bashful)";
  return false;
}

bool move(const char* dir, uint32_t ms, String& err) {
  if (!strcasecmp(dir, "stop")) { motor::stop("move stop"); return true; }
  if (const char* why = proximity::motionBlock()) { err = why; return false; }
  if (g_state == ALARM) { err = "alarm is ringing"; return false; }
  if (ms == 0) ms = 500;
  if (ms > MOTOR_MAX_RUN_MS) { err = "duration_ms must be <= " + String(MOTOR_MAX_RUN_MS); return false; }
  int a = 0, b = 0;
  if (!strcasecmp(dir, "forward")) {
    a = b = 1;
  }
  else if (!strcasecmp(dir, "backward")) a = b = -1;
  else if (!strcasecmp(dir, "left")) { a = -1; b = 1; }
  else if (!strcasecmp(dir, "right")) { a = 1; b = -1; }
  else if (!strcasecmp(dir, "wiggle")) { motor::motion(motor::WIGGLE); if (!motor::busy()) { err = motor::lastStopReason(); return false; } g_lastInteraction = millis(); return true; }
  else if (!strcasecmp(dir, "dance")) { motor::motion(motor::EXCITED); if (!motor::busy()) { err = motor::lastStopReason(); return false; } g_lastInteraction = millis(); return true; }
  else { err = "direction must be forward, backward, left, right, wiggle, dance or stop"; return false; }
  g_lastInteraction = millis();
  motor::run(a, b, ms, dir);
  if (!motor::busy()) { err = motor::lastStopReason(); return false; }
  personality::event(personality::EV_COMMAND, pctx(), millis());
  return true;
}

static void handleAlarm(uint32_t now) {
  alarm_clock::Event ev = alarm_clock::update();
  if (ev == alarm_clock::RING) {
    voice::cancel();
    g_askUntil=0;
    touch::resetGesture();
    motor::stop("alarm priority");
    enter(ALARM);
    alarmVolume(true);
    if (alarm_clock::snoozeCount() == 0) personality::event(personality::EV_ALARM_RESET, pctx(), now);
    if (!alarm_clock::isTest() && alarm_clock::snoozeCount() == 0 && epochNow())
    {
      const Settings& s=settings::get();
      bool decided = s.lastPreheatFor==s.lastAlarmFired;
      wakelog::ringStarted(epochNow(), roomTemp(), decided && s.requestedAt != 0);
      wakelog::details(s.lastAlarmFired, env::read().humidity, decided?s.requestedAt:0, decided ? alarm_clock::lastPreheatNote() : "not requested");
    }
    g_alarmTick = now;
    g_alarmShake = now;
    sounds::phrase(alarmLine());
    if (!alarm_clock::locked() && settings::get().wakeConfirm && proximity::available()) {
      proximity::wakeBegin();                  // she can also stop it by walking up to the robot
      display::caption("WALK TO ME!", 3000);
    } else {
      proximity::wakeEnd();                    // feature off or no sensor: touch / web only
      display::caption(alarm_clock::snoozeCount() >= ALARM_MAX_SNOOZES ? "LAST CHANCE!" : "WAKE UP " OWNER_NAME "!", 3000);
    }
    if (alarm_clock::locked()) {
      display::setExpr(alarm_clock::snoozeCount()==0 ? display::MISCHIEVOUS :
                       alarm_clock::snoozesLeft() ? display::ANNOYED : display::ANGRY);
      display::caption("Hold 2s to wake",3500);
    }
  } else if (ev == alarm_clock::RING_TIMEOUT) {
    audio::stopPlayback();
    wakelog::gaveUp();
    personality::event(personality::EV_ALARM_RESET, pctx(), now);
    proximity::wakeEnd();
    motor::stop("alarm timeout");
    alarmVolume(false);
    enter(SLEEPING);
  } else if (ev == alarm_clock::PREHEAT_PRESSED) {
    g_askUntil=0;
    display::caption("Preheat requested", 4000);
  }
  if (g_state == ALARM) {
    if (!alarm_clock::ringing()) {            // stopped from web / serial / API
      proximity::wakeEnd();
      motor::stop("alarm stopped");
      alarmVolume(false);
      audio::stopPlayback();
      if (!alarm_clock::snoozed()) wakelog::gaveUp("remote");
      else wakelog::noteSnooze(alarm_clock::snoozeCount());   // stopped remotely: no honest "minutes to get up"
      enter(alarm_clock::snoozed() ? SLEEPING : IDLE);
      return;
    }
    if (!alarm_clock::locked() && settings::get().wakeConfirm && proximity::wakeConfirmed()) {
      stopAlarmGotUp("walked up to the robot");
      return;
    }
    if (!motor::busy() && !audio::isPlaying() && now - g_alarmTick > 2500) {
      g_alarmTick = now;
      static int n = 0;
      ++n;                                     // beep, name, beep, name, ... and the rude line every 6th
      if (n % 6 == 0) sounds::phrase(alarmLine());
      else if (n % 2 == 0) sounds::phrase(sounds::NAME_CALL);
      else sounds::chirp(ALARM_MUSIC ? sounds::MELODY : sounds::ALARM);
    }
#if ALARM_MOVE
    {   // shuffle forward / back (same time each way, net ~0) with the sound: motors pause while audio plays (power-supply protection), so this alternates
        static uint32_t spinAt = 0;
        static bool spinLeft = true;
#if ALARM_MOVE_WITH_SOUND
        motor::allowWithSound(600);                // refreshed every loop; expires by itself when the alarm ends
        const bool soundOk = true;
        const uint32_t gap = 500;
#else
        const bool soundOk = !audio::isPlaying();
        const uint32_t gap = ALARM_SPIN_GAP_MS;
#endif
        if (!motor::busy() && soundOk && !touch::pressed() && now - spinAt > gap) {
            spinAt = now;
            spinLeft = !spinLeft;
            motor::run(spinLeft ? 1 : -1, spinLeft ? 1 : -1, ALARM_SPIN_MS, spinLeft ? "alarm fwd" : "alarm back");   // forward, then back by the same time
            if (!motor::busy()) spinAt = now - gap + 400;                        // refused (e.g. sound just ended): retry soon
        }
    }
#endif
    static uint32_t waitMs=2800;
    if (alarm_clock::locked() && now-g_alarmShake>=waitMs && !audio::isPlaying() && !motor::busy()
        && !touch::pressed() && touch::rawLevel()!=TOUCH_ACTIVE_HIGH && proximity::autonomousReady()) {
      if (motor::catchHop()) {
        g_alarmShake=now;
        waitMs=3000+esp_random()%5100;
      }
    }
  }
}

// ---- proximity events ----
static proactive::Speech<sounds::PHRASE_COUNT> speech;
static proactive::Episode temperature, humidity;

void remoteWake() {
  if (g_state==SLEEPING || g_state==BOOTING) enter(IDLE);
  if (g_state==IDLE || g_state==HAPPY) g_lastInteraction=millis();
}

static int localHour() {
  if(!net::timeValid()) return -1;
  time_t clock=time(nullptr);
  struct tm lt={};
  return localtime_r(&clock,&lt) ? lt.tm_hour : -1;
}

static bool silentRoom() {
  return !motor::busy() && !motor::remoteActive() && !audio::isPlaying() &&
         !audio::streamActive() && !g_overrideUntil;
}

static void handleProximity(uint32_t now) {
  if(proximity::consumeObstacleStop()) display::caption(proximity::stopMessage(),2000);
  if(!proximity::consumeArrived() || !settings::get().greetOn || !silentRoom()) return;
  if(g_state!=IDLE && g_state!=SLEEPING) return;
  const int hour=localHour();
  if(hour<7 || hour>=22) return;
  remoteWake();
  personality::event(personality::EV_COMMAND,pctx(),now);
  const auto line=insight::status().bond<BOND_LONELY_BELOW ? sounds::LONELY : sounds::HELLO;
  if(speech.allow(line,proactive::GREETING,now,hour)) sounds::phrase(line);
}

static void handleVoice() {
  voice::Phase p = voice::phase();
  if (voiceActive() || g_state == SURPRISED) {
    switch (p) {
      case voice::CONNECTING:
      case voice::LISTENING:
      case voice::UPLOADING:
        if (g_state != LISTENING && g_state != SURPRISED) enter(LISTENING);
        break;
      case voice::THINKING: if (g_state != THINKING) enter(THINKING); break;
      case voice::SPEAKING: if (g_state != SPEAKING) enter(SPEAKING); break;
      default: break;
    }
  }
  voice::Result r = voice::takeResult();
  if (r == voice::VR_NONE) return;
  g_lastInteraction = millis();
  switch (r) {
    case voice::VR_OK:
      enter(HAPPY, 1500);
      insight::onPet(5);
      personality::event(personality::EV_CONVO_END, pctx(), millis(), voice::lastTranscript());
      break;
    case voice::VR_NO_SPEECH:
      enter(SHY, 2500);
      display::caption("I didn't catch that", 2500);
      break;
    case voice::VR_OFFLINE:
    case voice::VR_BACKEND_ERROR:
      enter(ERROR, 3000);
      sounds::phrase(sounds::NO_CONNECT);
      display::caption(sounds::text(sounds::NO_CONNECT), 3000);
      personality::event(personality::EV_TASK_FAILED, pctx(), millis(), "Can't reach my brain", 3000);
      break;
    default:
      if (voiceActive()) enter(IDLE);
      break;
  }
}

static void showRemark(display::Expr face,const char* text,uint32_t ms) {
  personality::cancel();
  g_infoShown=false;
  display::setExpr(face);
  g_overrideExpr=face;
  g_overrideUntil=millis()+ms;
  display::caption(text,ms);
}

static void noteInsight(insight::Event ev,uint32_t now) {
  if(ev==insight::E_NONE || ev==insight::E_COMFORT_CHANGED || node::configured()) return;
  // A room trend alone cannot establish timer state or a successful press.
  g_pending=ev;
  g_pendingAt=now;
}

bool askHeatNow(String& err) {
  if (g_state != IDLE) { err = "robot is not idle"; return false; }
  const heater::Decision d = heater::check("touch");
  if (!d.allowed) { err = d.reason; return false; }
  const env::Reading r = env::read();
  char text[40];
  if (r.valid) snprintf(text, sizeof(text), "%.1f C - double-tap: heat", r.tempC);
  else snprintf(text, sizeof(text), "double-tap: heat");
  g_askUntil = millis() + ASK_HEAT_WINDOW_MS;
  showRemark(display::COLD, text, ASK_HEAT_WINDOW_MS);
  sounds::phrase(sounds::HEAT_ASK);
  return true;
}

static void handleEnvironment(uint32_t now) {
  if(g_askUntil && int32_t(now-g_askUntil)>=0) g_askUntil=0;
  const env::Reading r=env::read();
  const auto comfort=r.valid ? insight::comfortOf(r.tempC,settings::get().targetTemp) : insight::C_UNKNOWN;
  const auto rh=r.valid ? insight::humidOf(r.humidity) : insight::H_UNKNOWN;
  const bool cold=comfort==insight::C_COLD || comfort==insight::C_CHILLY;
  const bool hot=comfort==insight::C_HOT;
  const bool tempEvent=temperature.observe(!r.valid?-1:cold?1:hot?2:0,now);
  const bool humidEvent=humidity.observe(!r.valid?-1:rh==insight::H_DRY?1:rh==insight::H_DAMP?2:0,now);
  if(g_pending!=insight::E_NONE && now-g_pendingAt>PENDING_KEEP_MS) g_pending=insight::E_NONE;
  if(g_state!=IDLE || !silentRoom()) return;
  if(g_pending!=insight::E_NONE) {
    const auto ev=g_pending;
    g_pending=insight::E_NONE;
    if(ev==insight::E_HEAT_CONFIRMED) showRemark(display::CONTENT,"Room warming",4500);
    else if(ev==insight::E_HEAT_ENDED || ev==insight::E_HEAT_FELL)
      showRemark(display::COLD,"Room cooling",4500);
    else showRemark(display::SAD,"No room rise",4500);
    return;
  }
  if(!r.valid || (!tempEvent && !humidEvent)) return;
  const int hour=localHour();
  char text[40];
  if(tempEvent) {
    temperature.delivered=true;
    const auto st=insight::status();
    const bool watching=st.heat==insight::HC_WATCHING || (st.heat==insight::HC_CONFIRMED && !st.heatTimerEnded);
    if(cold && r.calibrated && !watching && heater::check("touch").allowed &&
       speech.allow(sounds::HEAT_ASK,proactive::ASK,now,hour)) {
      g_askUntil=now+ASK_HEAT_WINDOW_MS;
      snprintf(text,sizeof(text),"%.1f C - double-tap: heat",r.tempC);
      showRemark(display::COLD,text,ASK_HEAT_WINDOW_MS);
      sounds::phrase(sounds::HEAT_ASK);
      return;
    }
    const auto line=cold?sounds::COLD:sounds::TOO_HOT;
    if(r.calibrated && !watching && speech.allow(line,proactive::TEMPERATURE,now,hour)) sounds::phrase(line);
    const char* label=!r.calibrated ? "Check calibration" :
      cold ? (esp_random()%2?"A little chilly":"Time for socks?") :
             (esp_random()%2?"Feeling warm":"A warm room");
    snprintf(text,sizeof(text),"%.1f C %s",r.tempC,label);
    showRemark(cold?display::COLD:display::SURPRISED,text,4000);
    return;
  }
  humidity.delivered=true;
  const auto line=rh==insight::H_DRY?sounds::TOO_DRY:sounds::TOO_DAMP;
  if(speech.allow(line,proactive::HUMIDITY,now,hour)) sounds::phrase(line);
  snprintf(text,sizeof(text),"Humidity %.0f%%",r.humidity);
  showRemark(display::SHY,text,4000);
}

static void handleIdle(uint32_t now) {
  if(g_state!=IDLE || g_overrideUntil || motor::remoteActive() || motor::busy()) return;
  if(now-g_lastInteraction>IDLE_TO_SLEEP_MS) {enter(SLEEPING); return;}
  if(personality::active()) return;
  if(now-g_lastInteraction>IDLE_TO_SLEEP_MS-20000) {
    g_infoShown=false;
    if(display::expr()!=display::SLEEPY) display::setExpr(display::SLEEPY);
  } else if(!g_infoShown && now-g_lastInfo>45000) {
    g_infoShown=true;
    g_lastInfo=now;
    display::setExpr(display::INFO);
  } else if((g_infoShown && now-g_lastInfo>5000) || display::expr()==display::SLEEPY) {
    g_infoShown=false;
    g_lastInfo=now;
    display::setExpr(display::GENTLE);
  }
}

// Steamy "radiator is warming up" face - shown ONLY when the heater node's own temperature check says confirmed.
static void handleNodeVerdict(uint32_t now) {
  static bool wasConfirmed = false;
  if (!node::configured()) return;
  node::Status n = node::status();
  if (n.reachable && n.snap.parsed) wakelog::verdict(n.snap.pressEpoch,n.snap.verdict);
  bool conf = n.reachable && n.snap.parsed && strcmp(n.snap.verdict, "confirmed") == 0;
  if (conf && !wasConfirmed && g_state == IDLE && !g_overrideUntil) {
    personality::cancel();
    g_overrideExpr = display::HEATING;
    g_overrideUntil = now + 15000;
    personality::event(personality::EV_TASK_OK, persona::C_IDLE, now, nullptr, 15300);   // real: node verdict 'confirmed'
    display::setExpr(display::HEATING);
    display::caption("Radiator is warming up", 6000);
  }
  wasConfirmed = conf;
}

void update(uint32_t now) {
  noteInsight(insight::update(now), now);   // runs in every state, even while ringing
  handleNodeVerdict(now);
  handleAlarm(now);
  if (personality::update(now, pctx())) showStateFace(g_state);   // overlay finished: back to the state's own face
  if (g_state == ALARM) return;
  if ((motor::remoteActive() || motor::busy()) && touch::pressed()) {
    motor::stop("touched while moving");
    enter(SURPRISED,1800);
  }
  handleProximity(now);
  handleVoice();

  if (g_overrideUntil && (int32_t)(now - g_overrideUntil) >= 0) {
    g_overrideUntil = 0;
    enter(g_state);   // restore the state's own face
  }
  if (g_holdUntil && (int32_t)(now - g_holdUntil) >= 0) {
    g_holdUntil = 0;
    if (!voiceActive()) enter(IDLE);
  }
  if (g_overrideUntil) return;
  static bool connected=false, sawNetwork=false, below=false;
  const bool online=net::connected();
  const bool restored=online && !connected && sawNetwork;
  connected=online;
  sawNetwork |= online;
  if(g_state==IDLE && silentRoom()) {
    env::Reading r=env::read();
    const float target=settings::get().targetTemp;
    if(r.valid && r.tempC<=target-0.5f) below=true;
    if(restored) showRemark(display::WIFI_OK,"Back online",2200);
    else if(below && r.valid && r.tempC>=target) {
      below=false;
      showRemark(display::TARGET_OK,"Room at target",3500);
    }
  }
  handleEnvironment(now);
  handleIdle(now);
}


bool personaFire(const char* face, String& err) { return personality::fire(face, pctx(), millis(), err); }
void personaPrint(Print& out) { personality::printTo(out, millis()); }
void personaSim(const char* what, String& out) {
  uint32_t now = millis();
  using namespace personality;
  if (!strcmp(what, "wake")) event(EV_WAKE, pctx(), now, nullptr, 0);
  else if (!strcmp(what, "tap")) event(EV_TAP, pctx(), now);
  else if (!strcmp(what, "snooze")) event(EV_SNOOZE, pctx(), now);
  else if (!strcmp(what, "praise")) event(EV_CONVO_END, pctx(), now, "good robot, I love you");
  else if (!strcmp(what, "convo")) event(EV_CONVO_END, pctx(), now, "what time is it");
  else if (!strcmp(what, "fail")) event(EV_TASK_FAILED, pctx(), now, "Test: task failed", 3000);
  else if (!strcmp(what, "ok")) event(EV_TASK_OK, pctx(), now, nullptr, 0);
  else if (!strcmp(what, "cmd")) event(EV_COMMAND, pctx(), now);
  else if (!strcmp(what, "pet")) event(EV_PET_APP, pctx(), now);
  else if (!strcmp(what, "reset")) event(EV_ALARM_RESET, pctx(), now);
  else { out = "sim events: wake tap snooze praise convo fail ok cmd pet reset"; return; }
  out = "";
}

}  // namespace robot
