#include "diagnostics.h"
#include "config.h"
#include "pins.h"
#include "settings.h"
#include "eventlog.h"
#include "motor.h"
#include "proximity.h"
#include "heater_node.h"
#include "personality.h"
#include "sprites.h"
#include "touch.h"
#include "audio.h"
#include "sounds.h"
#include "display.h"
#include "environment.h"
#include "alarm.h"
#include "switchbot.h"
#include "netclient.h"
#include "voice_client.h"
#include "robot_state.h"
#include "web_server.h"
#include "insight.h"
#include "wakelog.h"
#include <Wire.h>
#include <esp_system.h>

namespace diag {

// ---------------------------------------------------------------- test runner
enum Test { T_NONE, T_MOTOR, T_MIC, T_SPEAKER, T_TOUCH, T_RECORD };
static Test g_test = T_NONE;
static uint32_t g_testAt = 0, g_lastPrint = 0;
static int g_step = 0;
static bool g_stepPrinted = false;
static String g_line;

static int16_t* g_rec = nullptr;
static size_t g_recLen = 0, g_recCap = 0;
static uint32_t g_micMax0 = 0, g_micMax1 = 0;

bool testRunning() { return g_test != T_NONE; }

const char* resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "panic (crash)";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "other watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    case ESP_RST_BROWNOUT: return "BROWNOUT (supply voltage dropped)";
    case ESP_RST_USB: return "USB";
    case ESP_RST_EXT: return "external pin";
    default: return "other";
  }
}

bool brownoutAtBoot() { return esp_reset_reason() == ESP_RST_BROWNOUT; }

void i2cScan(Print& p) {
  int n = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      const char* what = (a == 0x3C || a == 0x3D) ? "SSD1306 OLED" : (a == 0x44 || a == 0x45) ? "SHT3X" : "unknown";
      p.printf("[I2C] 0x%02X  %s\n", a, what);
      n++;
    }
  }
  p.printf("[I2C] %d device(s) on SDA=GPIO%d SCL=GPIO%d. Expected: 0x3C or 0x3D (OLED) and 0x44 or 0x45 (SHT3X)\n", n,
           PIN_I2C_SDA, PIN_I2C_SCL);
}

void printStatus(Print& p) {
  env::Reading r = env::read();
  p.printf("[STATUS] %s %s  state=%s face=%s uptime=%us\n", ROBOT_NAME, FW_VERSION, robot::stateName(robot::state()),
           display::exprName(display::expr()), (unsigned)(millis() / 1000));
  p.printf("[STATUS] OLED %s | audio %s | SHT3X %s", display::ok() ? "OK" : "MISSING", audio::ok() ? "OK" : audio::error(),
           env::sensorPresent() ? "OK" : "MISSING");
  if (r.valid) p.printf(" %.2f C %.1f %%RH (age %us)\n", r.tempC, r.humidity, (unsigned)(r.ageMs / 1000));
  else p.printf(" (no valid reading: %s)\n", env::lastError());
  p.printf("[STATUS] touch raw=%d pressed=%d | motor %s | voice %s\n", touch::rawLevel(), touch::pressed(),
           motor::currentName(), voice::phaseName(voice::phase()));
  p.printf("[STATUS] Wi-Fi %s %s | time %s | web %s\n", net::connected() ? "connected" : "offline",
           net::connected() ? WiFi.localIP().toString().c_str() : "", net::timeValid() ? "synced" : "NOT synced",
           web::passwordConfigured() ? "password set" : "READ-ONLY (no WEB_PASSWORD)");
  const Settings& s = settings::get();
  p.printf("[STATUS] alarm %s %02u:%02u ringing=%d snoozed=%d | heat control=%s auto=%s target=%.1f\n",
           s.alarmOn ? "ON" : "off", s.alarmHour, s.alarmMin, alarm_clock::ringing(), alarm_clock::snoozed(),
           s.heatControl ? "on" : "off", s.autoHeat ? "on" : "off", s.targetTemp);
  bot::Status b = bot::status();
  p.printf("[STATUS] bot %s | %s | last press %s %s\n", s.botMac[0] ? s.botMac : "(no MAC)", b.activity,
           bot::stateName(b.press), b.detail);
}

void printDiagnostics(Print& p) {
  printStatus(p);
  p.printf("[DIAG] reset reason: %s\n", resetReason());
  if (brownoutAtBoot())
    p.println("[DIAG] !!! last reset was a BROWNOUT: check battery, boost converter and motor start current");
  p.printf("[DIAG] heap free=%u min=%u largest=%u\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
           (unsigned)ESP.getMaxAllocHeap());
  p.printf("[DIAG] flash %u KB, sketch %u KB, free OTA space %u KB\n", (unsigned)(ESP.getFlashChipSize() / 1024),
           (unsigned)(ESP.getSketchSize() / 1024), (unsigned)(ESP.getFreeSketchSpace() / 1024));
  audio::Stats a = audio::stats();
  p.printf("[DIAG] audio blocks=%u partialWrites=%u writeTimeouts=%u shortReads=%u underruns=%u micDropped=%u maxLoop=%uus vol=%u%%\n",
           a.blocks, a.partialWrites, a.writeTimeouts, a.shortReads, a.underruns, a.micDropped, a.maxLoopUs, audio::volume());
  p.printf("[DIAG] SHT3X good=%u fail=%u addr=0x%02X last=%s\n", env::goodCount(), env::failCount(), env::address(),
           env::lastError());
  p.printf("[DIAG] motor watchdog trips=%u last stop=%s\n", motor::watchdogTrips(), motor::lastStopReason());
  motor::printPins(p);
  p.printf("[DIAG] offline voice clips compiled: %s\n", sounds::voiceClipsCompiled() ? "yes" : "no (chirps only)");
  p.printf("[DIAG] events with errors so far: %u\n", eventlog::errorCount());
  settings::printTo(p);
  i2cScan(p);
}

// ---------------------------------------------------------------- tests
struct MotorTestStep { const char* name; int8_t a, b; };
static const MotorTestStep MT[] = {
    {"motor A forward", 1, 0}, {"motor A reverse", -1, 0}, {"motor B forward", 0, 1},
    {"motor B reverse", 0, -1}, {"both forward", 1, 1}, {"both reverse", -1, -1}};
static const int MT_N = sizeof(MT) / sizeof(MT[0]);

static void startTest(Test t) {
  motor::stop("test start");
  g_test = t;
  g_testAt = millis();
  g_lastPrint = 0;
  g_step = -1;
  g_stepPrinted = false;
  g_micMax0 = g_micMax1 = 0;
}

static void endTest(const char* msg) {
  g_test = T_NONE;
  motor::stop("test end");
  audio::micStop();
  Serial.println(msg);
}

static void runMotorTest(uint32_t now) {
  const uint32_t STEP = MOTOR_TEST_STEP_MS + 700;   // run + pause
  int step = (now - g_testAt) / STEP;
  if (step >= MT_N) {
    endTest("[TEST] motor test done. Report which wheel moved in each step and its direction.\n"
            "[TEST] If one motor never moves while its IN pins show 1: check driver channel supply, motor wires, solder joints.\n"
            "[TEST] If 'both' steps move only one wheel but single steps move both: supply sags under load (measure 5V during the step).");
    return;
  }
  if (step != g_step) {
    g_step = step;
    g_stepPrinted = false;
    const MotorTestStep& s = MT[step];
    Serial.printf("[TEST] step %d/%d: %s for %d ms\n", step + 1, MT_N, s.name, MOTOR_TEST_STEP_MS);
    motor::run(s.a, s.b, MOTOR_TEST_STEP_MS, s.name);
  }
  if (!g_stepPrinted && now - g_testAt - (uint32_t)step * STEP > 300) {
    g_stepPrinted = true;
    motor::printPins(Serial);
  }
}

static void runMicTest(uint32_t now) {
  if (now - g_lastPrint >= 250) {
    g_lastPrint = now;
    uint32_t s0, s1;
    audio::slotLevels(s0, s1);
    if (s0 > g_micMax0) g_micMax0 = s0;
    if (s1 > g_micMax1) g_micMax1 = s1;
    int bars = audio::micLevelRms() / 200;
    if (bars > 40) bars = 40;
    char b[41];
    memset(b, '#', bars);
    b[bars] = 0;
    Serial.printf("[MIC] slot0=%6u slot1=%6u level=%5u %s\n", s0, s1, audio::micLevelRms(), b);
  }
  if (now - g_testAt > 4000) {
    Serial.printf("[MIC] peak slot0=%u slot1=%u (MIC_SLOT=%d)\n", g_micMax0, g_micMax1, MIC_SLOT);
    if (g_micMax0 < 20 && g_micMax1 < 20) Serial.println("[MIC] FAIL: no signal on either slot. Check SD=GPIO3, SCK=GPIO8, WS=GPIO7, 3.3V, L/R=GND.");
    else if ((MIC_SLOT == 0 && g_micMax1 > g_micMax0 * 4) || (MIC_SLOT == 1 && g_micMax0 > g_micMax1 * 4))
      Serial.println("[MIC] signal is on the OTHER slot: change MIC_SLOT in config.h");
    else Serial.println("[MIC] OK: signal on the configured slot. Speaking should raise the level clearly.");
    endTest("[TEST] mic test done");
  }
}

static const audio::Note SPK_TEST[] = {{440, 400}, {0, 150}, {880, 400}, {0, 150}, {1760, 400}, {0, 2000}};

static void runSpeakerTest(uint32_t now) {
  if (g_step < 0) {
    g_step = 0;
    Serial.printf("[SPK] 440 Hz, 880 Hz, 1760 Hz at volume %u%%, then 2 s of digital silence (listen for hiss)\n", audio::volume());
    audio::playNotes(SPK_TEST, sizeof(SPK_TEST) / sizeof(SPK_TEST[0]));
  }
  if (now - g_testAt > 500 && !audio::isPlaying()) {
    audio::Stats s = audio::stats();
    Serial.printf("[SPK] done. partialWrites=%u writeTimeouts=%u. Expect three clean beeps and silence after.\n",
                  s.partialWrites, s.writeTimeouts);
    endTest("[TEST] speaker test done");
  }
}

static int g_touchLast = -1;

static void runTouchTest(uint32_t now) {
  int raw = touch::rawLevel();
  if (raw != g_touchLast) {
    g_touchLast = raw;
    Serial.printf("[TOUCH] t=%5ums GPIO6=%s (%s)\n", (unsigned)(now - g_testAt), raw ? "HIGH" : "LOW",
                  (raw == TOUCH_ACTIVE_HIGH) ? "counts as TOUCHED" : "released");
  }
  if (now - g_testAt > 10000) endTest("[TEST] touch test done. If touching shows LOW, set TOUCH_ACTIVE_HIGH 0 in config.h");
}

bool consumeTouch(touch::Event e) {
  if (g_test != T_TOUCH || e == touch::NONE) return false;
  Serial.printf("[TOUCH] event %s\n", touch::name(e));
  return true;
}

static void runRecord(uint32_t now) {
  if (g_step < 0) {
    if (!audio::micCapturing()) {
      if (now - g_testAt > 1500) endTest("[REC] mic did not start (still playing?)");
      return;
    }
    g_step = 0;
    Serial.println("[REC] recording 2 s - speak now");
  }
  int16_t tmp[320];
  size_t n;
  while ((n = audio::micRead(tmp, 320, 0)) > 0 && g_recLen < g_recCap) {
    if (g_recLen + n > g_recCap) n = g_recCap - g_recLen;
    memcpy(g_rec + g_recLen, tmp, n * sizeof(int16_t));
    g_recLen += n;
  }
  if (g_recLen >= g_recCap || now - g_testAt > RECORD_TEST_MS + 2000) {
    audio::micStop();
    int32_t peak = 0;
    for (size_t i = 0; i < g_recLen; i++) peak = max<int32_t>(peak, abs((int32_t)g_rec[i]));
    Serial.printf("[REC] %u samples, peak %d. Playing back.\n", (unsigned)g_recLen, (int)peak);
    audio::playPcm(g_rec, g_recLen);
    g_test = T_NONE;
  }
}

static void startRecord() {
  if (!g_rec) {
    g_recCap = AUDIO_RATE * RECORD_TEST_MS / 1000;
    g_rec = (int16_t*)malloc(g_recCap * sizeof(int16_t));
    if (!g_rec) {
      Serial.println("[REC] not enough RAM for the test buffer");
      return;
    }
  }
  audio::stopPlayback();
  g_recLen = 0;
  startTest(T_RECORD);
  audio::micStart();
}

// ---------------------------------------------------------------- commands
static void help() {
  Serial.println(F(
      "Commands (Serial 115200):\n"
      " help | status | diagnostics | settings | insight | wakelog | i2c scan | wifi status\n"
      " h happy | z sleep | t tone | r record+play | p replay | x / stop  emergency stop\n"
      " w forward | s back | a left | d right | 0 stop\n"
      " persona | persona on|off | persona fire <face> | persona sim <wake|tap|snooze|praise|convo|fail|ok|cmd|pet|reset>\n"
      " prox (laser distance) | motor test | motor a|b|both forward|reverse | motor stop | motor invert a|b on|off\n"
      " mic test | speaker test | touch test | vol <0-85>\n"
      " alarm HH:MM | alarmoff | alarmtest | snooze | alarmstop | time <unix seconds>\n"
      " heater (one SwitchBot press, policy checked) | ask heat (ask now, 2 taps to confirm) | heat on|off (auto preheat) | heat control on|off\n"
      " target <C> | preheat <min>\n"
      " bot scan | bot connect | bot status | bot press | bot disconnect | bot save <mac>\n"
      " voice (start conversation) | voice test | say <text>\n"
      " demo | demo full"));
}

static void motorCmd(String a) {
  a.trim();
  if (a == "test") { startTest(T_MOTOR); Serial.println("[TEST] motor test: A fwd, A rev, B fwd, B rev, both fwd, both rev"); return; }
  if (a == "stop") { motor::stop("serial"); motor::printPins(Serial); return; }
  if (a.startsWith("invert ")) {
    String r = a.substring(7);
    Settings& s = settings::get();
    bool on = r.endsWith("on");
    if (r.startsWith("a")) s.invertA = on;
    else if (r.startsWith("b")) s.invertB = on;
    else { Serial.println("usage: motor invert a|b on|off"); return; }
    motor::setInvert(s.invertA, s.invertB);
    settings::save();
    Serial.printf("[MOTOR] invert A=%d B=%d (saved)\n", s.invertA, s.invertB);
    return;
  }
  int sp = a.indexOf(' ');
  String which = sp > 0 ? a.substring(0, sp) : a, dirs = sp > 0 ? a.substring(sp + 1) : "";
  int dir = dirs == "forward" ? 1 : dirs == "reverse" ? -1 : 0;
  if (!dir) { Serial.println("usage: motor a|b|both forward|reverse"); return; }
  int ma = (which == "a" || which == "both") ? dir : 0;
  int mb = (which == "b" || which == "both") ? dir : 0;
  if (!ma && !mb) { Serial.println("usage: motor a|b|both forward|reverse"); return; }
  motor::run(ma, mb, MOTOR_TEST_STEP_MS, "serial test");
  Serial.printf("[MOTOR] %s %s for %d ms\n", which.c_str(), dirs.c_str(), MOTOR_TEST_STEP_MS);
  motor::printPins(Serial);
}

static void botCmd(String a) {
  a.trim();
  if (a == "scan") Serial.println(bot::requestScan() ? "[BOT] scanning 5 s..." : "[BOT] busy");
  else if (a == "connect") Serial.println(bot::requestConnectTest() ? "[BOT] connecting..." : "[BOT] busy");
  else if (a == "disconnect") bot::requestDisconnect();
  else if (a == "press") {
    heater::Decision d = heater::press("serial");
    Serial.printf("[BOT] %s: %s\n", d.allowed ? "requested" : "REFUSED", d.reason);
  } else if (a.startsWith("save ")) {
    char m[18];
    if (!bot::normalizeMac(a.substring(5).c_str(), m)) { Serial.println("[BOT] bad MAC"); return; }
    strlcpy(settings::get().botMac, m, sizeof(settings::get().botMac));
    settings::save();
    Serial.printf("[BOT] saved %s\n", m);
  } else {
    bot::Status s = bot::status();
    Serial.printf("[BOT] mac=%s ble=%s activity=%s\n", settings::get().botMac, s.bleReady ? "started" : "not started", s.activity);
    Serial.printf("[BOT] last press: %s ack=%d response=%s detail=%s\n", bot::stateName(s.press), s.acknowledged,
                  bot::responseText(s.responseCode), s.detail);
    heater::Decision d = heater::check("status");
    Serial.printf("[BOT] press allowed now: %s (%s), presses today %u\n", d.allowed ? "yes" : "no", d.reason,
                  (unsigned)heater::pressesToday());
  }
}

void handleCommand(String line) {
  line.trim();
  String c = line;
  c.toLowerCase();
  if (!c.length()) return;
  Settings& s = settings::get();

  // single-letter legacy commands
  if (c == "h") robot::happy(true);
  else if (c == "z") robot::sleep();
  else if (c == "t") sounds::chirp(sounds::BEEP);
  else if (c == "r") startRecord();
  else if (c == "p") {
    if (g_rec && g_recLen) audio::playPcm(g_rec, g_recLen);
    else Serial.println("[REC] nothing recorded yet, use r");
  }
  else if (c == "w") motor::motion(motor::FORWARD);
  else if (c == "s") motor::motion(motor::BACKWARD);
  else if (c == "a") motor::motion(motor::TURN_LEFT);
  else if (c == "d") motor::motion(motor::TURN_RIGHT);
  else if (c == "0") motor::stop("serial 0");
  else if (c == "x" || c == "stop") { demo::abort(); g_test = T_NONE; robot::emergencyStop("serial"); }
  else if (c == "help" || c == "?") help();
  else if (c == "status") printStatus(Serial);
  else if (c == "diagnostics" || c == "diag") printDiagnostics(Serial);
  else if (c == "settings") settings::printTo(Serial);
  else if (c == "wakelog") {
    Serial.printf("[WAKE] %d mornings (newest first)\n", wakelog::count());
    for (int i = 0; i < wakelog::count(); i++) {
      wakelog::Morning m = wakelog::get(i);
      Serial.printf("[WAKE] ring %lu  up after %s min  snoozes %u  preheat %s  %.1fC -> %.1fC\n",
                    (unsigned long)m.ringEpoch, m.minutesToUp == 0xFFFF ? "--" : String(m.minutesToUp).c_str(),
                    m.snoozes, m.preheated ? "yes" : "no", m.tempRingX10 / 10.0f, m.tempUpX10 / 10.0f);
    }
  }
  else if (c == "insight") {
    insight::Status st = insight::status();
    Serial.printf("[INSIGHT] comfort=%s humidity=%s score=%d trend=%.2f C/h bond=%d\n",
                  insight::comfortName(st.comfort), insight::humidName(st.humid), st.comfortScore,
                  st.trendPerHour, st.bond);
    Serial.printf("[INSIGHT] heater check=%s start=%.1f rise=%.1f elapsed=%us timerEnded=%d (inferred, not measured)\n",
                  insight::heatName(st.heat), st.heatStartC, st.heatRiseC, (unsigned)st.heatElapsedS, st.heatTimerEnded);
  }
  else if (c == "i2c scan") i2cScan(Serial);
  else if (c == "wifi status") {
    net::printStatus();
    Serial.printf("[WIFI] time %s, backend %s\n", net::timeValid() ? "synced" : "NOT synced",
                  net::serverKnown() ? net::serverString() : "not discovered yet");
  }
  else if (c == "mic test") { startTest(T_MIC); audio::micStart(); Serial.println("[MIC] 4 s: stay quiet 2 s, then speak"); }
  else if (c == "speaker test") startTest(T_SPEAKER);
  else if (c == "touch test") { startTest(T_TOUCH); g_touchLast = -1; Serial.println("[TOUCH] 10 s: tap, then hold"); }
  else if (c == "prox" || c == "proximity") proximity::printTo(Serial);
  else if (c == "node") node::printTo(Serial);
  else if (c == "persona") robot::personaPrint(Serial);
  else if (c == "persona on" || c == "persona off") {
    personality::setEnabled(c == "persona on");
    Serial.printf("[PERSONA] behaviour layer %s\n", c == "persona on" ? "ON" : "OFF (robot behaves as before)");
  }
  else if (c.startsWith("persona fire ")) {
    String err;
    if (robot::personaFire(c.substring(13).c_str(), err)) Serial.println("[PERSONA] showing it (ends by itself)");
    else Serial.println("[PERSONA] refused: " + err);
  }
  else if (c.startsWith("persona sim ")) {
    String out;
    robot::personaSim(c.substring(12).c_str(), out);
    Serial.println(out.length() ? "[PERSONA] " + out : String("[PERSONA] event sent through the normal path"));
  }
  else if (c == "sprites") {
    Serial.printf("[SPRITES] %u clip(s) imported; current face is %s\n", (unsigned)sprites::count(),
                  display::spriteActive() ? "bitmap art" : "drawn");
    for (size_t i = 0; i < sprites::count(); i++) {
      const sprites::Clip* k = sprites::at(i);
      Serial.printf("[SPRITES]  %-16s %2u frame(s) mode=%u\n", k->name, k->frames, k->mode);
    }
  }
  else if (c.startsWith("motor ")) motorCmd(c.substring(6));
  else if (c.startsWith("vol ")) {
    int v = c.substring(4).toInt();
    s.volume = constrain(v, 0, AUDIO_VOLUME_MAX);
    audio::setVolume(s.volume);
    settings::save();
    Serial.printf("[AUDIO] volume %u%% (max %d)\n", s.volume, AUDIO_VOLUME_MAX);
  }
  else if (c.startsWith("alarm ") && c.length() >= 10) {
    int h = c.substring(6, 8).toInt(), m = c.substring(9, 11).toInt();
    if (c[8] != ':' || h < 0 || h > 23 || m < 0 || m > 59) Serial.println("usage: alarm 07:30");
    else {
      alarm_clock::set(h, m);
      if (!net::timeValid()) Serial.println("[ALARM] warning: clock not synced (Wi-Fi/NTP or 'time <unix>')");
    }
  }
  else if (c == "alarmoff") alarm_clock::cancel();
  else if (c == "alarmtest") alarm_clock::startTest();
  else if (c == "alarmstop") alarm_clock::stopRinging();
  else if (c == "snooze") {
    if (alarm_clock::ringing()) robot::onTouch(touch::TAP);   // same path as tapping the robot
    else Serial.println("[ALARM] not ringing");
  }
  else if (c.startsWith("time ")) {
    long long t = atoll(c.substring(5).c_str());
    if (t < 1700000000LL) Serial.println("usage: time <unix seconds>, e.g. time 1796950000");
    else {
      net::setManualTime((time_t)t);
      Serial.println("[TIME] clock set manually");
    }
  }
  else if (c == "ask heat") {
    String err;
    if (robot::askHeatNow(err)) Serial.println("[HEAT] asking now: double-tap the touch pad within 20 s to request ONE press");
    else Serial.printf("[HEAT] not asking: %s\n", err.c_str());
  }
  else if (c == "heater") {
    heater::Decision d = heater::press("serial heater");
    Serial.printf("[HEAT] %s: %s\n", d.allowed ? "requested" : "REFUSED", d.reason);
  }
  else if (c == "heat on" || c == "heat off") {
    s.autoHeat = c == "heat on";
    settings::save();
    Serial.printf("[HEAT] automatic preheat %s%s\n", s.autoHeat ? "ON" : "off",
                  (s.autoHeat && !s.heatControl) ? " (but heating control is disabled: 'heat control on')" : "");
  }
  else if (c == "heat control on" || c == "heat control off") {
    s.heatControl = c.endsWith("on");
    settings::save();
    Serial.printf("[HEAT] heating control %s\n", s.heatControl ? "ENABLED" : "disabled");
  }
  else if (c.startsWith("target ")) {
    float t = c.substring(7).toFloat();
    if (t < 10 || t > 26) Serial.println("target must be 10-26");
    else { s.targetTemp = t; settings::save(); Serial.printf("[HEAT] target %.1f C\n", t); }
  }
  else if (c.startsWith("preheat ")) {
    int m = c.substring(8).toInt();
    if (m < 5 || m > 180) Serial.println("preheat must be 5-180 minutes");
    else { s.preheatMin = m; settings::save(); Serial.printf("[HEAT] preheat %d min\n", m); }
  }
  else if (c.startsWith("bot")) botCmd(c.length() > 3 ? c.substring(4) : String("status"));
  else if (c == "voice") Serial.println(robot::startVoice() ? "[VOICE] listening..." : "[VOICE] busy or alarm ringing");
  else if (c == "voice test") {
    Serial.printf("[VOICE] Wi-Fi %s, backend %s\n", net::connected() ? "ok" : "OFFLINE",
                  net::serverKnown() ? net::serverString() : "unknown (will discover)");
    Serial.println(voice::say("Hello! This is my voice test. If you can hear me, text to speech works.")
                       ? "[VOICE] requested TTS from backend, listen..." : "[VOICE] busy");
  }
  else if (c.startsWith("say ")) Serial.println(voice::say(line.substring(4).c_str()) ? "[VOICE] speaking" : "[VOICE] busy");
  else if (c == "demo") demo::startSimple();
  else if (c == "demo full") demo::start();
  else Serial.printf("unknown command \"%s\" - type help\n", line.c_str());
}

void begin() {
  Serial.println(F("Type 'help' for commands."));
}

void update(uint32_t now) {
  while (Serial.available()) {
    char ch = (char)Serial.read();
    if (ch == '\n' || ch == '\r') {
      if (g_line.length()) handleCommand(g_line);
      g_line = "";
    } else if (g_line.length() < 120) {
      g_line += ch;
    }
  }
  switch (g_test) {
    case T_MOTOR: runMotorTest(now); break;
    case T_MIC: runMicTest(now); break;
    case T_SPEAKER: runSpeakerTest(now); break;
    case T_TOUCH: runTouchTest(now); break;
    case T_RECORD: runRecord(now); break;
    default: break;
  }
}

}  // namespace diag
