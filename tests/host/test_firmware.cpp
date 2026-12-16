// Host unit tests for the hardware-independent firmware logic.
// Build + run: tests/host/run_host_tests.sh   (Linux/macOS/WSL, g++ 9+)
#include "Arduino.h"
#include "driver/gpio.h"
#include "pins.h"
#include "config.h"
#include "environment.h"
#include "switchbot.h"
#include "alarm.h"
#include "insight.h"
#include "wakelog.h"
#include "web_server.h"
#include "audio.h"
#include "touch.h"
#include "motor.h"
#include "voice_client.h"
#include <cstdlib>

void host_advance(uint32_t ms);

static int g_fail = 0, g_pass = 0;
#define CHECK(cond)                                                                 \
  do {                                                                              \
    if (cond) g_pass++;                                                             \
    else { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); }       \
  } while (0)

static time_t utc(int y, int mo, int d, int h, int mi) {
  struct tm t = {};
  t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi;
  return timegm(&t);
}

static void testSht() {
  uint8_t beef[2] = {0xBE, 0xEF};
  CHECK(env::crc8(beef, 2) == 0x92);                       // datasheet example
  uint8_t raw[6] = {0x66, 0x66, 0, 0x80, 0x00, 0};
  raw[2] = env::crc8(raw, 2);
  raw[5] = env::crc8(raw + 3, 2);
  float t, h;
  CHECK(env::decode(raw, t, h));
  CHECK(fabsf(t - 24.999f) < 0.01f);
  CHECK(fabsf(h - 50.0f) < 0.01f);
  raw[5] ^= 1;
  CHECK(!env::decode(raw, t, h));                          // CRC error detected
}

static void testBot() {
  uint8_t f[8];
  CHECK(bot::buildPress(f, "") == 3);
  CHECK(f[0] == 0x57 && f[1] == 0x01 && f[2] == 0x00);
  CHECK(bot::crc32((const uint8_t*)"123456789", 9) == 0xCBF43926u);   // standard check value
  size_t n = bot::buildPress(f, "123456789");
  CHECK(n == 7 && f[1] == 0x11 && f[2] == 0xCB && f[3] == 0xF4 && f[4] == 0x39 && f[5] == 0x26 && f[6] == 0x00);
  char m[18];
  CHECK(bot::normalizeMac("C1:23:45:67:89:AB", m) && strcmp(m, "c1:23:45:67:89:ab") == 0);
  CHECK(bot::normalizeMac("c1-23-45-67-89-ab", m));
  CHECK(!bot::normalizeMac("c1:23:45", m));
  CHECK(!bot::normalizeMac("zz:23:45:67:89:ab", m));
  CHECK(strcmp(bot::stateName(bot::PHYSICAL_STATE_UNKNOWN), "PHYSICAL_STATE_UNKNOWN") == 0);
}

static void testAlarm() {
  setenv("TZ", TZ_UK, 1);
  tzset();
  using alarm_clock::occurrenceFor;
  using alarm_clock::inPreheatWindow;
  // winter (GMT): 10 Dec 2026 06:00 local -> today 07:30
  time_t now = utc(2026, 12, 10, 6, 0);
  CHECK(occurrenceFor(now, 7, 30, 0) == utc(2026, 12, 10, 7, 30));
  // 07:32: inside the 5 min firing window -> still today's; without window -> tomorrow
  now = utc(2026, 12, 10, 7, 32);
  CHECK(occurrenceFor(now, 7, 30, 300) == utc(2026, 12, 10, 7, 30));
  CHECK(occurrenceFor(now, 7, 30, 0) == utc(2026, 12, 11, 7, 30));
  // 07:40 (rebooted late): too late, never ring late
  now = utc(2026, 12, 10, 7, 40);
  CHECK(occurrenceFor(now, 7, 30, 300) == utc(2026, 12, 11, 7, 30));
  // midnight crossing: alarm 00:10, preheat 30 min starts 23:40 the evening before
  now = utc(2026, 12, 10, 23, 45);
  time_t occ = occurrenceFor(now, 0, 10, 0);
  CHECK(occ == utc(2026, 12, 11, 0, 10));
  CHECK(inPreheatWindow(now, occ, 30));
  CHECK(!inPreheatWindow(utc(2026, 12, 10, 23, 30), occ, 30));
  // preheat 07:00 for 07:30
  CHECK(inPreheatWindow(utc(2026, 12, 10, 7, 0), utc(2026, 12, 10, 7, 30), 30));
  CHECK(!inPreheatWindow(utc(2026, 12, 10, 7, 30), utc(2026, 12, 10, 7, 30), 30));
  // BST starts Sun 28 Mar 2027: 07:30 local = 06:30 UTC
  now = utc(2027, 3, 28, 0, 30);   // 00:30 GMT, before the change
  CHECK(occurrenceFor(now, 7, 30, 0) == utc(2027, 3, 28, 6, 30));
  // BST ends Sun 25 Oct 2026: 07:30 local = 07:30 UTC
  now = utc(2026, 10, 24, 22, 0);  // 23:00 BST on Saturday
  CHECK(occurrenceFor(now, 7, 30, 0) == utc(2026, 10, 25, 7, 30));
  // summer: 07:30 BST = 06:30 UTC
  CHECK(occurrenceFor(utc(2026, 7, 1, 5, 0), 7, 30, 0) == utc(2026, 7, 1, 6, 30));
}

static void testJson() {
  String b = "{\"hour\": 7, \"minute\":30, \"expression\":\"happy\", \"auto_heat\": true, \"t\":\"21.5\"}";
  double v;
  String s;
  bool f;
  CHECK(web::jsonNumber(b, "hour", v) && v == 7);
  CHECK(web::jsonNumber(b, "minute", v) && v == 30);
  CHECK(web::jsonNumber(b, "t", v) && fabs(v - 21.5) < 1e-9);
  CHECK(web::jsonString(b, "expression", s) && s == "happy");
  CHECK(web::jsonBool(b, "auto_heat", f) && f);
  CHECK(!web::jsonNumber(b, "missing", v));
  CHECK(!web::jsonString(b, "hour", s));
}

static void testUlaw() {
  CHECK(audio::ulawDecode(0xFF) == 0);
  CHECK(audio::ulawDecode(0x7F) == 0);
  CHECK(audio::ulawDecode(0x00) == -32124);
  CHECK(audio::ulawDecode(0x80) == 32124);
}

static void setTouch(bool on) { digitalWrite(PIN_TOUCH, on == TOUCH_ACTIVE_HIGH ? HIGH : LOW); }

static touch::Event step(uint32_t ms) {
  touch::Event got = touch::NONE;
  for (uint32_t i = 0; i < ms; i += 5) {
    host_advance(5);
    touch::Event e = touch::update(millis());
    if (e != touch::NONE) got = e;
  }
  return got;
}

static void testTouch() {
  setTouch(false);
  touch::begin();
  step(100);
  setTouch(true);
  CHECK(step(150) == touch::NONE);
  setTouch(false);
  CHECK(step(100) == touch::TAP);
  // bounce shorter than debounce -> nothing
  setTouch(true);
  step(20);
  setTouch(false);
  CHECK(step(2000) == touch::NONE);
  // three quick taps -> TAP, TAP, MULTI_TAP
  touch::Event e[3];
  for (int i = 0; i < 3; i++) {
    setTouch(true);
    step(100);
    setTouch(false);
    e[i] = step(150);
  }
  CHECK(e[0] == touch::TAP && e[1] == touch::TAP && e[2] == touch::MULTI_TAP);
  step(2000);
  // long press fires once while held, release is swallowed
  setTouch(true);
  CHECK(step(1200) == touch::LONG_PRESS);
  CHECK(step(1000) == touch::NONE);
  setTouch(false);
  CHECK(step(200) == touch::NONE);
}

static int pin(int p) { return gpio_get_level((gpio_num_t)p); }

static void runMotors(uint32_t ms) {
  for (uint32_t i = 0; i < ms; i += 5) {
    host_advance(5);
    motor::update(millis());
  }
}

static void testMotor() {
  motor::begin();
  motor::setInvert(false, false);
  // P0 regression: both motors must be driven at the same time
  motor::run(1, 1, 500, "both");
  CHECK(pin(PIN_M1A) == 1 && pin(PIN_M1B) == 0 && pin(PIN_M2A) == 1 && pin(PIN_M2B) == 0);
  runMotors(300);
  CHECK(pin(PIN_M1A) == 1 && pin(PIN_M2A) == 1);
  runMotors(300);
  CHECK(!motor::busy() && pin(PIN_M1A) == 0 && pin(PIN_M2A) == 0);
  motor::run(-1, -1, 500, "both rev");
  CHECK(pin(PIN_M1B) == 1 && pin(PIN_M2B) == 1 && pin(PIN_M1A) == 0 && pin(PIN_M2A) == 0);
  motor::stop();
  // single motors
  motor::run(1, 0, 300, "a");
  CHECK(pin(PIN_M1A) == 1 && pin(PIN_M2A) == 0 && pin(PIN_M2B) == 0);
  motor::stop();
  motor::run(0, -1, 300, "b rev");
  CHECK(pin(PIN_M2B) == 1 && pin(PIN_M1A) == 0 && pin(PIN_M1B) == 0);
  motor::stop();
  // reversal inserts dead time
  static const motor::Step rev[] = {{1, 1, 200}, {-1, -1, 200}};
  motor::play(rev, 2, "rev");
  runMotors(205);
  CHECK(pin(PIN_M1A) == 0 && pin(PIN_M1B) == 0 && pin(PIN_M2A) == 0 && pin(PIN_M2B) == 0);   // dead time
  runMotors(MOTOR_DEAD_TIME_MS + 10);
  CHECK(pin(PIN_M1B) == 1 && pin(PIN_M2B) == 1);
  motor::stop();
  // duration clamp
  motor::run(1, 1, 60000, "long");
  runMotors(MOTOR_MAX_RUN_MS + 20);
  CHECK(!motor::busy() && pin(PIN_M1A) == 0 && pin(PIN_M2A) == 0);
  // inversion flips only the chosen motor
  motor::setInvert(false, true);
  motor::run(1, 1, 300, "inv");
  CHECK(pin(PIN_M1A) == 1 && pin(PIN_M2B) == 1 && pin(PIN_M2A) == 0);
  motor::stop();
  motor::setInvert(false, false);
  // never both inputs of one channel high
  // brownout fix: soft start, duty ramps from MOTOR_DUTY_START_PCT to MOTOR_DUTY_MAX_PCT
  {
    motor::stop();
    runMotors(MOTOR_DEAD_TIME_MS + 10);
    motor::run(1, -1, 600, "ramp");
    uint32_t d0 = g_ledc_duty[PIN_M1A], e0 = g_ledc_duty[PIN_M2B];
    CHECK(d0 == (uint32_t)(MOTOR_DUTY_START_PCT * 255 / 100) && e0 == d0 && g_ledc_duty[PIN_M1B] == 0);
    runMotors(MOTOR_SOFTSTART_MS / 2);
    CHECK(g_ledc_duty[PIN_M1A] > d0 && g_ledc_duty[PIN_M1A] < (uint32_t)(MOTOR_DUTY_MAX_PCT * 255 / 100));
    runMotors(MOTOR_SOFTSTART_MS);
    CHECK(g_ledc_duty[PIN_M1A] == (uint32_t)(MOTOR_DUTY_MAX_PCT * 255 / 100));
    motor::stop();
    CHECK(g_ledc_duty[PIN_M1A] == 0 && g_ledc_duty[PIN_M2B] == 0);
    runMotors(MOTOR_DEAD_TIME_MS + 10);
  }
  // brownout fix: a wheel that just ran one way rests MOTOR_DEAD_TIME_MS before running the other way,
  // even with a short coast step in between (the old sway reversed after only 100 ms and reset the board)
  {
    static const motor::Step sway[] = {{1, -1, 180}, {0, 0, 100}, {-1, 1, 180}};
    motor::stop();
    motor::play(sway, 3, "sway");
    CHECK(pin(PIN_M1A) == 1 && pin(PIN_M2B) == 1);
    runMotors(180 + 100 + 10);                                  // coast done, reverse requested
    CHECK(pin(PIN_M1B) == 0 && pin(PIN_M2A) == 0);              // still resting
    runMotors(MOTOR_DEAD_TIME_MS - 100);
    CHECK(pin(PIN_M1B) == 1 && pin(PIN_M2A) == 1);              // now reversed
    runMotors(400);
    CHECK(!motor::busy());
    static const motor::Step same[] = {{1, 1, 100}, {0, 0, 50}, {1, 1, 100}};
    motor::play(same, 3, "same");                               // same direction: no extra rest
    runMotors(160);
    CHECK(pin(PIN_M1A) == 1 && pin(PIN_M2A) == 1);
    motor::stop();
  }
  // brownout fix: motors stay off while sound plays, then resume and finish
  if (audio::ok() || audio::begin()) {
    static const audio::Note beep[] = {{440, 200}};
    motor::stop();
    audio::playNotes(beep, 1);
    CHECK(audio::isPlaying());
    motor::run(1, 1, 300, "while speaking");
    CHECK(motor::busy() && pin(PIN_M1A) == 0 && pin(PIN_M2A) == 0);      // held, not driven
    runMotors(500);
    CHECK(motor::busy() && pin(PIN_M1A) == 0 && pin(PIN_M2A) == 0);      // still held while playing
    audio::stopPlayback();
    runMotors(MOTOR_RESUME_AFTER_AUDIO_MS / 2);
    CHECK(pin(PIN_M1A) == 0);                                            // rail recovery gap
    runMotors(MOTOR_RESUME_AFTER_AUDIO_MS);
    CHECK(pin(PIN_M1A) == 1 && pin(PIN_M2A) == 1);                       // resumed
    audio::playNotes(beep, 1);                                           // sound starts mid-motion
    runMotors(10);
    CHECK(pin(PIN_M1A) == 0 && pin(PIN_M2A) == 0);
    audio::stopPlayback();
    runMotors(MOTOR_RESUME_AFTER_AUDIO_MS + 400);
    CHECK(!motor::busy());                                               // finished normally
    audio::playNotes(beep, 1);                                           // endless sound: motion dropped
    motor::run(1, 1, 300, "dropped");
    runMotors(MOTOR_MAX_PAUSE_MS + 50);
    CHECK(!motor::busy() && pin(PIN_M1A) == 0);
    audio::stopPlayback();
    runMotors(MOTOR_RESUME_AFTER_AUDIO_MS + 10);
  } else {
    printf("  (audio::begin failed on host: speech/motor priority test skipped)\n");
  }
  for (int a = -1; a <= 1; a++)
    for (int b = -1; b <= 1; b++) {
      motor::run(a, b, 100, "x");
      CHECK(!(pin(PIN_M1A) && pin(PIN_M1B)) && !(pin(PIN_M2A) && pin(PIN_M2B)));
      motor::stop();
    }
}

static void testVad() {
  voice::Vad v;
  for (int i = 0; i < 15; i++) v.calibrate(100);
  int started = 0, ended = 0;
  for (int i = 0; i < 10 && !started; i++) started = v.feed(150, 20) == 1;   // noise: nothing
  CHECK(!started);
  for (int i = 0; i < 10 && !started; i++) started = v.feed(3000, 20) == 1;
  CHECK(started);
  for (int i = 0; i < 20; i++) v.feed(3000, 20);
  for (int i = 0; i < 60 && !ended; i++) ended = v.feed(120, 20) == 3;
  CHECK(ended);
  CHECK(v.quietMs >= VAD_END_SILENCE_MS);
}

static void testWakelog() {
  wakelog::begin();
  CHECK(wakelog::count() == 0);
  CHECK(wakelog::minutesBetween(1000, 1000 + 12 * 60) == 12);
  CHECK(wakelog::minutesBetween(1000, 1000 + 89) == 1);       // rounds to nearest minute
  CHECK(wakelog::minutesBetween(2000, 1000) == 0);            // clock went backwards: never negative
  CHECK(wakelog::toX10(17.26f) == 173);
  CHECK(wakelog::toX10(NAN) == INT16_MIN);
  wakelog::ringStarted(1800000000, 15.2f, true);
  CHECK(wakelog::sessionOpen());
  wakelog::ringStarted(1800000300, 15.5f, false);             // snooze re-ring: same morning
  CHECK(wakelog::count() == 1);
  wakelog::gotUp(1800000000 + 17 * 60, 2, 18.4f);
  wakelog::Morning m = wakelog::get(0);
  CHECK(m.minutesToUp == 17 && m.snoozes == 2 && m.preheated == 1);
  CHECK(m.tempRingX10 == 152 && m.tempUpX10 == 184);
  CHECK(!wakelog::sessionOpen());
  for (int d = 1; d <= 9; d++) { wakelog::ringStarted(1800000000 + d * 86400, 16, false); wakelog::gaveUp(); }
  CHECK(wakelog::count() == wakelog::DAYS);                   // keeps only the last 7
  CHECK(wakelog::get(0).ringEpoch == 1800000000u + 9 * 86400 && wakelog::get(0).minutesToUp == 0xFFFF);
}

static void testInsight() {
  using namespace insight;
  // comfort classes relative to a 20 C target
  CHECK(comfortOf(NAN, 20) == C_UNKNOWN);
  CHECK(comfortOf(16.5f, 20) == C_COLD);
  CHECK(comfortOf(18.8f, 20) == C_CHILLY);
  CHECK(comfortOf(20.4f, 20) == C_COMFY);
  CHECK(comfortOf(22.6f, 20) == C_WARM);
  CHECK(comfortOf(27.5f, 20) == C_HOT);
  CHECK(humidOf(25) == H_DRY && humidOf(50) == H_OK && humidOf(72) == H_DAMP);
  CHECK(comfortScore(20, 50, 20) == 100);
  CHECK(comfortScore(17, 50, 20) < comfortScore(23, 50, 20));       // cold hurts more than warm
  CHECK(comfortScore(20, 75, 20) < 100);
  CHECK(comfortScore(NAN, 50, 20) == -1);
  // trend: +1.2 C/h rising line over 30 min (one point per minute, oldest first)
  float t[40]; uint32_t a[40];
  for (int i = 0; i < 40; i++) { a[i] = (39 - i) * 60; t[i] = 18.0f + 1.2f * (i / 60.0f); }
  float tr = trendPerHour(t, a, 40, 30);
  CHECK(fabsf(tr - 1.2f) < 0.01f);
  CHECK(isnan(trendPerHour(t, a, 5, 30)));                         // too little data
  // heater verdicts
  const uint32_t MIN = 60000;
  CHECK(evaluateHeat(17.0f, 17.1f, 17.2f, 5 * MIN) == HC_WATCHING);
  CHECK(evaluateHeat(17.0f, 17.4f, 17.6f, 12 * MIN) == HC_CONFIRMED);
  CHECK(evaluateHeat(17.0f, 17.1f, 17.2f, 31 * MIN) == HC_NO_RISE);
  CHECK(evaluateHeat(17.0f, 16.4f, 17.0f, 10 * MIN) == HC_FELL);    // press probably switched it OFF
  CHECK(evaluateHeat(NAN, 17.0f, 17.0f, MIN) == HC_NO_DATA);
  // heater timer end: needs >= 1 h of confirmed heating and a clear drop from the peak
  CHECK(!heatingEnded(21.0f, 20.5f, 30 * MIN));
  CHECK(!heatingEnded(21.0f, 20.8f, 125 * MIN));
  CHECK(heatingEnded(21.0f, 20.5f, 125 * MIN));
  CHECK(strcmp(heatName(HC_CONFIRMED), "confirmed") == 0 && strcmp(comfortName(C_CHILLY), "chilly") == 0);
}

int main() {
  testSht();
  testBot();
  testAlarm();
  testJson();
  testUlaw();
  testTouch();
  testMotor();
  testVad();
  testInsight();
  testWakelog();
  printf("host tests: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
