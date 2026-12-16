#include "display.h"
#include "config.h"
#include "audio.h"
#include "environment.h"
#include "settings.h"
#include "eventlog.h"
#include "sprites.h"
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <time.h>
#include <math.h>

namespace display {

#define W SSD1306_WHITE
#define K SSD1306_BLACK

static Adafruit_SSD1306 d(OLED_W, OLED_H, &Wire, -1);
static bool g_ok = false;
static uint8_t g_addr = 0;
static Expr g_expr = BOOT;
static uint32_t g_exprAt = 0, g_drawAt = 0, g_frame = 0;
static char g_caption[24] = "";
static uint32_t g_captionUntil = 0;
static uint32_t g_nextBlink = 3000, g_blinkStart = 0;
static bool g_cat = false;
static const sprites::Clip* g_clip = nullptr;   // imported bitmap art for the current expression (nullptr = drawn face)
static int g_lastSpriteFrame = -1;
static spriteplayer::Jitter g_jit;            // random-blink timeline state (JITTER clips)
static bool g_capShown = false;

bool begin() {
  for (uint8_t a = 0x3C; a <= 0x3D && !g_addr; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) g_addr = a;
  }
  if (!g_addr) {
    LOGE("OLED", "no SSD1306 at 0x3C/0x3D - continuing without display");
    return false;
  }
  // periphBegin=false: Wire is already started by setup() with the robot's pins
  g_ok = d.begin(SSD1306_SWITCHCAPVCC, g_addr, true, false);
  if (!g_ok) {
    LOGE("OLED", "SSD1306 init failed at 0x%02X (out of memory?)", g_addr);
    return false;
  }
  d.clearDisplay();
  d.display();
  LOGI("OLED", "SSD1306 128x64 at 0x%02X, %u bitmap clip(s) imported", g_addr, (unsigned)sprites::count());
  g_clip = sprites::find(exprName(g_expr));
  return true;
}

bool ok() { return g_ok; }
void setCat(bool on) { g_cat = on; g_drawAt = 0; }
bool cat() { return g_cat; }
uint8_t address() { return g_addr; }
Expr expr() { return g_expr; }

void setExpr(Expr e) {
  if (e == g_expr) return;
  g_expr = e;
  g_exprAt = millis();
  g_drawAt = 0;
  g_clip = sprites::find(exprName(e));        // art replaces the drawn face for exactly the expressions that have art
  g_lastSpriteFrame = -1;
  g_jit = spriteplayer::Jitter(); g_jit.seed = spriteplayer::mix32(millis() ^ 0xA5A5u);
}

bool spriteActive() { return g_clip != nullptr; }

bool reserved(Expr e) { return e == LOW_BATTERY || e == CHARGING; }   // no battery/charger hardware: never claim a state we cannot measure

uint32_t oneShotMs(Expr e) {
  const sprites::Clip* c = sprites::find(exprName(e));
  return (c && c->mode == spriteplayer::ONCE) ? spriteplayer::total(c->frames, c->ms) : 0;
}

void caption(const char* text, uint32_t ms) {
  strlcpy(g_caption, text ? text : "", sizeof(g_caption));
  g_captionUntil = millis() + ms;
  g_drawAt = 0;
}

const char* exprName(Expr e) {
  static const char* n[] = {"boot", "idle", "happy", "excited", "listening", "thinking", "speaking",
                            "sleeping", "surprised", "shy", "cold", "alarm", "error", "info", "sleepy",
                            "heating", "target_ok", "wifi_connecting", "wifi_ok", "curious", "content", "angry", "sad", "waking",
                            "gentle", "mischievous", "annoyed", "bashful", "low_battery", "charging"};
  return (unsigned)e < sizeof(n) / sizeof(n[0]) ? n[e] : "?";
}

// ---------------------------------------------------------------- primitives
static void thickArc(int cx, int cy, int half, int rise, int thick) {
  for (int x = -half; x <= half; x++) {
    int y = cy - rise + (int)((long)rise * x * x / ((long)half * half));
    d.fillRect(cx + x, y, 1, thick, W);
  }
}

static void heart(int x, int y, int r) {
  d.fillCircle(x - r, y, r, W);
  d.fillCircle(x + r, y, r, W);
  d.fillTriangle(x - 2 * r, y + 1, x + 2 * r, y + 1, x, y + 2 * r + 2, W);
}

static void zed(int x, int y, int s) {
  d.drawLine(x, y, x + s, y, W);
  d.drawLine(x + s, y, x, y + s, W);
  d.drawLine(x, y + s, x + s, y + s, W);
}

// four-point twinkle star, s = arm length
static void sparkle(int x, int y, int s) {
  if (g_cat && y < 20) { x += x < 64 ? 16 : -16; y += 5; }       // keep clear of the cat ears
  d.drawLine(x - s, y, x + s, y, W);
  d.drawLine(x, y - s, x, y + s, W);
  if (s > 2) { d.drawPixel(x - 1, y - 1, W); d.drawPixel(x + 1, y - 1, W); d.drawPixel(x - 1, y + 1, W); d.drawPixel(x + 1, y + 1, W); }
}

// little water drop (sweat / tear)
static void drop(int x, int y) {
  d.fillTriangle(x, y - 4, x - 2, y, x + 2, y, W);
  d.fillCircle(x, y + 1, 2, W);
}

static void blush(int dy) {
  for (int i = 0; i < 3; i++) {
    d.drawLine(8 + i * 5, 48 + dy, 11 + i * 5, 43 + dy, W);
    d.drawLine(106 + i * 5, 48 + dy, 109 + i * 5, 43 + dy, W);
  }
}

static void eye(int cx, int cy, int h, int lookX, int lookY) {
  if (h < 6) {
    d.fillRoundRect(cx - 13, cy - 2, 27, 4, 2, W);
    return;
  }
  d.fillRoundRect(cx - 13, cy - h / 2, 27, h, h < 22 ? h / 2 - 1 : 11, W);
  if (h > 20) {
    d.fillCircle(cx + 5 + lookX, cy - h / 4 + lookY, 5, K);
    d.fillCircle(cx - 5 + lookX, cy + h / 5 + lookY, 2, K);
  }
}

static void smallMouth(int cx, int cy) {
  thickArc(cx - 4, cy, 4, -3, 2);
  thickArc(cx + 4, cy, 4, -3, 2);
}

static void centered(const char* s, int y, int size = 1) {
  d.setTextColor(W);
  d.setTextSize(size);
  d.setCursor((OLED_W - 6 * size * (int)strlen(s)) / 2, y);
  d.print(s);
}

static int blinkHeight(uint32_t now, int open) {
  if (now >= g_nextBlink && g_blinkStart == 0) g_blinkStart = now;
  if (g_blinkStart) {
    uint32_t t = now - g_blinkStart;
    if (t < 60) return open / 2;
    if (t < 130) return 4;
    if (t < 190) return open / 2;
    g_blinkStart = 0;
    g_nextBlink = now + 2000 + (esp_random() % 4000);
  }
  return open;
}

// ---------------------------------------------------------------- faces
// thick line made of parallel 1 px lines
static void tline(int x0, int y0, int x1, int y1, int t) {
  for (int k = 0; k < t; k++) d.drawLine(x0, y0 + k, x1, y1 + k, W);
}
// '^' eye
static void caret(int cx, int cy, int s) { tline(cx - s, cy + s / 2, cx, cy - s / 2, 3); tline(cx, cy - s / 2, cx + s, cy + s / 2, 3); }
// '>' and '<' eyes
static void gtEye(int cx, int cy, int s) { tline(cx - s, cy - s, cx + s, cy, 3); tline(cx + s, cy, cx - s, cy + s, 3); }
static void ltEye(int cx, int cy, int s) { tline(cx + s, cy - s, cx - s, cy, 3); tline(cx - s, cy, cx + s, cy + s, 3); }
// calm closed eye: thin smile-shaped arc
static void calmEye(int cx, int cy) { thickArc(cx, cy + 4, 11, 6, 3); }
// tall rounded oval eye (the "attentive" look)
static void ovalEye(int cx, int cy, int h) {
  if (h < 8) { d.fillRoundRect(cx - 9, cy - 1, 19, 3, 1, W); return; }
  d.fillRoundRect(cx - 5, cy - h / 2, 11, h, 5, W);
}
// half-lidded eye: flat lid, round lower half
static void lidEye(int cx, int cy, int r) {
  d.fillCircle(cx, cy, r, W);
  d.fillRect(cx - r - 1, cy - r - 1, 2 * r + 3, r + 1, K);
  tline(cx - r - 1, cy - 1, cx + r + 1, cy - 1, 3);
}
// open smile, tiny
static void tinySmile(int cx, int cy) { thickArc(cx, cy, 6, -4, 2); }
static void wavy(int x, int y, int h) {            // one steam line, smooth S-curve
  for (int i = 0; i < h; i++) { int dx = (int)lroundf(2.5f * sinf(i * 0.55f)); d.fillRect(x + dx, y - i, 3, 1, W); }
}
static void wifiArcs(int cx, int cy, int n) {      // n = 1..3 arcs of the Wi-Fi symbol
  for (int i = 1; i <= n; i++) {
    int r = 5 * i;
    for (int a = -45; a <= 45; a += 3) {
      float th = (a - 90) * 3.14159f / 180.0f;
      d.drawPixel(cx + (int)(r * cosf(th)), cy + (int)(r * sinf(th)), W);
      d.drawPixel(cx + (int)(r * cosf(th)), cy + (int)(r * sinf(th)) + 1, W);
    }
  }
  d.fillCircle(cx, cy, 2, W);
}

static void faceIdle(uint32_t now) {
  int h = blinkHeight(now, 26 + (int)((now / 1100) % 2));            // attentive ovals, gentle breathing
  int phase = (now / 1800) % 6;
  int look = phase == 1 ? -4 : phase == 4 ? 4 : 0;
  uint32_t cyc = now % 15000;
  if (cyc >= 9000 && cyc < 10800) {                                   // soft smile variant
    caret(34 + look, 28, 9); caret(94 + look, 28, 9);
    blush(2);
    tinySmile(64, 48);
  } else if (cyc >= 12500 && cyc < 14000) {                          // cheeky variant: one half-lid, one raised brow
    tline(24, 30, 44, 30, 3);
    d.fillRoundRect(85, 18, 19, 11, 5, W);
    tline(82, 14, 104, 11, 2);
    tinySmile(70, 49);
  } else {
    if (h <= 8) { calmEye(34 + look, 26); calmEye(94 + look, 26); }
    else { ovalEye(34 + look, 27, h); ovalEye(94 + look, 27, h); }
    tinySmile(64 + look / 2, 49);
    if ((now % 7000) < 1400) sparkle(115, 8 + (int)((now / 300) % 2), 3 - (int)((now / 350) % 2));
  }
}

static void faceHappy() {
  int bob = (g_frame % 2) ? 0 : 2;
  caret(34, 26 + bob, 11); caret(94, 26 + bob, 11);
  blush(bob);
  d.fillCircle(64, 43 + bob, 9, W);
  d.fillRect(52, 31 + bob, 25, 12, K);
  if (g_frame % 2) { sparkle(10, 9, 3); sparkle(118, 14, 2); } else { sparkle(14, 14, 2); sparkle(114, 8, 3); }
}

static void faceExcited() {
  int s = (g_frame % 2) ? 11 : 9;
  gtEye(30, 24, s); ltEye(98, 24, s);
  blush(4);
  d.fillCircle(64, 44, 9, W);
  d.fillRect(52, 33, 25, 11, K);
  d.fillCircle(64, 52, 4, W);                                          // tongue sticking out
  if (g_frame % 2) { sparkle(8, 8, 3); sparkle(120, 40, 2); } else { sparkle(120, 8, 3); sparkle(8, 40, 2); }
}

static void faceListening() {
  ovalEye(36, 27, 30); ovalEye(92, 27, 30);
  int lv = audio::micLevelRms() / 400;                                  // sound arcs on both sides grow with the mic level
  if (lv > 3) lv = 3;
  for (int i = 0; i <= lv; i++) {
    for (int a = -50; a <= 50; a += 4) {
      float th = a * 3.14159f / 180.0f;
      int r = 8 + i * 5;
      d.fillRect(14 - (int)(r * cosf(th)) + 12, 27 + (int)(r * sinf(th)), 2, 2, W);
      d.fillRect(114 + (int)(r * cosf(th)) - 12, 27 + (int)(r * sinf(th)), 2, 2, W);
    }
  }
  tinySmile(64, 50);
}

static void faceThinking(uint32_t now) {
  int lx = ((now / 400) % 4) < 2 ? 3 : -3;
  lidEye(34 + lx, 28, 10); lidEye(94 + lx, 28, 10);                    // half-lidded eyes, glancing around
  int dots = (now / 300) % 4;
  for (int i = 0; i < 3; i++) {
    if (i < dots) d.fillCircle(52 + i * 12, 6, 3, W);
    else d.drawCircle(52 + i * 12, 6, 3, W);
  }
  tline(58, 50, 70, 50, 2);
}

static void faceSpeaking(uint32_t now) {
  int h = blinkHeight(now, 28);
  ovalEye(34, 24, h); ovalEye(94, 24, h);
  int open = audio::outputLevel() / 18;   // 0..14
  if (open > 12) open = 12;
  d.fillRoundRect(54, 47 - open / 2, 20, 4 + open, 3, W);
  if (open > 4) d.fillRect(58, 49 - open / 2 + 1, 12, open - 2, K);
}

static void faceSleeping() {
  thickArc(32, 30, 13, -5, 3);
  thickArc(90, 30, 13, -5, 3);
  int br = 2 + (int)(g_frame % 6);                                   // snot bubble that breathes in and out
  d.drawCircle(60 + br / 2, 44, br, W);
  int n = g_frame % 4;
  if (n >= 1) zed(104, 20, 4);
  if (n >= 2) zed(112, 9, 6);
  if (n >= 3) zed(97, 4, 3);
  if (time(nullptr) > 1700000000) {
    time_t t = time(nullptr);
    struct tm tmv;
    localtime_r(&t, &tmv);
    char s[8];
    strftime(s, sizeof(s), "%H:%M", &tmv);
    centered(s, 52);
  }
}

static void faceSurprised() {
  d.fillCircle(33, 26, 15, W);
  d.fillCircle(94, 26, 15, W);
  d.fillCircle(33, 26, 6, K);
  d.fillCircle(94, 26, 6, K);
  d.drawCircle(64, 52, 6, W);
  d.drawCircle(64, 52, 5, W);
  d.fillRect(63, 2, 3, 6, W);
  d.fillRect(63, 10, 3, 2, W);
}

static void faceShy() {
  gtEye(32, 28, 8); ltEye(96, 28, 8);                                  // "please look at me" eyes
  blush(2); blush(-1);
  thickArc(64, 50, 6, -3, 2);
  heart(g_cat ? 100 : 112, 10 + (int)(g_frame % 3), 3);
}

static void faceCold() {
  int sh = (g_frame % 2) ? 1 : -1;
  d.fillRect(20 + sh, 24, 27, 5, W);
  d.fillRect(81 + sh, 24, 27, 5, W);
  for (int i = 0; i < 6; i++) {          // chattering teeth zigzag
    int x = 46 + i * 6 + sh;
    d.drawLine(x, 48, x + 3, 52, W);
    d.drawLine(x + 3, 52, x + 6, 48, W);
  }
  // snowflake
  int cx = g_cat ? 100 : 112, cy = 8;
  d.drawLine(cx - 5, cy, cx + 5, cy, W);
  d.drawLine(cx, cy - 5, cx, cy + 5, W);
  d.drawLine(cx - 4, cy - 4, cx + 4, cy + 4, W);
  d.drawLine(cx - 4, cy + 4, cx + 4, cy - 4, W);
  sparkle(14 + sh, 8 + (int)(g_frame % 3) * 2, 2);
}

static void faceAlarm() {
  int shake = (g_frame % 2) ? 2 : -2;
  d.fillCircle(30 + shake, 26, 13, W);
  d.fillCircle(97 + shake, 26, 13, W);
  d.fillCircle(34 + shake, 21, 5, K);
  d.fillCircle(101 + shake, 21, 5, K);
  // bell
  d.fillCircle(64 + shake, 20, 9, W);
  d.fillRect(55 + shake, 20, 19, 8, W);
  d.fillCircle(64 + shake, 31, 2, W);
  if (time(nullptr) > 1700000000) {
    time_t t = time(nullptr);
    struct tm tmv;
    localtime_r(&t, &tmv);
    char s[8];
    strftime(s, sizeof(s), "%H:%M", &tmv);
    centered(s, 44, 2);
  }
}

static void faceError() {
  for (int k = 0; k < 2; k++) {
    int cx = k ? 94 : 33;
    d.drawLine(cx - 9, 18, cx + 9, 36, W);
    d.drawLine(cx - 9, 19, cx + 9, 37, W);
    d.drawLine(cx + 9, 18, cx - 9, 36, W);
    d.drawLine(cx + 9, 19, cx - 9, 37, W);
  }
  thickArc(64, 54, 8, -3, 2);
  drop(20, 40 + (int)(g_frame % 4) * 3);
}

static void faceSleepy() {                                              // sleepy: heavy half-lids
  lidEye(34, 26, 11); lidEye(94, 26, 11);
  d.fillCircle(64, 48, 3, W);
  if (g_frame % 3 == 0) zed(106, 14, 4);
}

static void faceHeating() {                                             // radiator confirmed warming: happy closed eyes + steam
  caret(34, 34, 10); caret(94, 34, 10);
  int ph = (int)(g_frame % 4);
  wavy(26, 18 - ph % 2, 12); wavy(60, 16 + ph % 2, 14); wavy(94, 18 - ph % 2, 12);
  tinySmile(64, 52);
}

static void faceTargetOk() {                                            // relaxed: temperature reached
  calmEye(34, 30); calmEye(94, 30);
  tinySmile(64, 50);
  sparkle(110, 10, 3);
}

static void faceWifi(uint32_t now, bool ok) {
  caret(34, 40, 9); caret(94, 40, 9);
  wifiArcs(64, 28, ok ? 3 : 1 + (int)((now / 350) % 3));
  if (ok) { tline(56, 52, 62, 56, 2); tline(62, 56, 72, 48, 2); }
}

static void faceCurious(uint32_t now) {                                  // looks around with shiny eyes
  int side = ((now / 1300) % 3) == 0 ? -6 : ((now / 1300) % 3) == 1 ? 6 : 0;
  for (int k = 0; k < 2; k++) {
    int cx = k ? 94 : 34;
    d.fillRoundRect(cx - 14, 10, 29, 32, 13, W);
    d.fillCircle(cx + side, 27, 9, K);
    d.fillCircle(cx + side - 3, 23, 3, W);                               // shine
  }
  tinySmile(64, 52);
  for (int i = 0; i < 3; i++) d.drawLine(112 + i * 4, 6 - i, 116 + i * 4, 2 - i, W);
}

static void faceContent() {                                              // content: eyes closed, being petted
  calmEye(34, 28); calmEye(94, 28);
  blush(3);
  tinySmile(64, 48);
  heart(110, 12 + (int)(g_frame % 3), 4);
}

static void faceAngry(uint32_t now) {                                    // grumpy, not scary
  int sh = ((now / 120) % 2) ? 1 : 0;
  d.fillTriangle(16, 18 + sh, 46, 32 + sh, 46, 42 + sh, W);              // slanted lids: high outside, low inside
  d.fillTriangle(16, 18 + sh, 46, 42 + sh, 16, 34 + sh, W);
  d.fillTriangle(112, 18 + sh, 82, 32 + sh, 82, 42 + sh, W);
  d.fillTriangle(112, 18 + sh, 82, 42 + sh, 112, 34 + sh, W);
  thickArc(64, 54, 7, 4, 2);                                            // frown
  int cx = 108, cy = 8;                                                  // anger mark
  d.drawLine(cx - 4, cy - 1, cx + 4, cy - 1, W); d.drawLine(cx - 4, cy + 2, cx + 4, cy + 2, W);
  d.drawLine(cx - 1, cy - 4, cx - 1, cy + 5, W); d.drawLine(cx + 2, cy - 4, cx + 2, cy + 5, W);
}

static void faceSad() {                                                  // wronged, watery eyes
  for (int k = 0; k < 2; k++) {
    int cx = k ? 94 : 34;
    d.fillCircle(cx, 28, 15, W);
    d.fillCircle(cx, 31, 9, K);
    d.fillCircle(cx - 4, 26, 4, W);
    d.fillCircle(cx + 4, 33, 2, W);
  }
  tline(18, 8, 42, 13, 2); tline(110, 8, 86, 13, 2);                    // brows tilted up in the middle
  thickArc(64, 54, 5, 3, 2);
  drop(54, 50 + (int)(g_frame % 3));
}

static void faceWaking(uint32_t now) {                                   // just woke up
  int h = blinkHeight(now, 28);
  ovalEye(34, 28, h); ovalEye(94, 28, h);
  for (int i = 0; i < 3; i++) d.drawLine(8 - i * 3, 10 + i * 6, 14 - i * 3, 10 + i * 6 - 3, W);
  d.fillCircle(64, 50, 3, W);
}

static void faceBoot(uint32_t now) {
  centered(ROBOT_NAME, 14, 2);
  centered("V6 starting...", 38);
  int w = (int)((now - g_exprAt) / 20) % 100;
  d.drawRect(14, 52, 100, 6, W);
  d.fillRect(14, 52, w, 6, W);
}

static void faceInfo() {
  char s[28];
  if (time(nullptr) > 1700000000) {
    time_t t = time(nullptr);
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(s, sizeof(s), "%H:%M", &tmv);
  } else {
    strlcpy(s, "--:--", sizeof(s));
  }
  centered(s, 2, 3);
  env::Reading r = env::read();
  if (r.valid) snprintf(s, sizeof(s), "%.1f C  %.0f%%RH", r.tempC, r.humidity);
  else strlcpy(s, "sensor: no data", sizeof(s));
  centered(s, 32);
  const Settings& st = settings::get();
  if (st.alarmOn) snprintf(s, sizeof(s), "Alarm %02u:%02u", st.alarmHour, st.alarmMin);
  else strlcpy(s, "Alarm off", sizeof(s));
  centered(s, 44);
}

// Original little black-cat decoration: pointy ears in the top corners and whisker lines on the cheeks.
static void catDecor(uint32_t now) {
  bool up = g_expr == HAPPY || g_expr == EXCITED || g_expr == SURPRISED || g_expr == ALARM || g_expr == LISTENING;
  bool down = g_expr == SLEEPING || g_expr == SLEEPY || g_expr == COLD || g_expr == ERROR || g_expr == SHY;
  int rise = up ? 3 : down ? -3 : 0;
  int twitch = ((now / 100) % 120) < 3 ? 2 : 0;                      // right ear flicks now and then
  // solid pointed ears (right ear flicks)
  d.fillTriangle(3, 14 - rise, 9, 0 - rise, 20, 11, W);
  d.fillTriangle(124, 14 - rise + twitch, 118, 0 - rise + twitch, 107, 11, W);
  if (g_expr != BOOT && g_expr != INFO && g_expr != ALARM && g_expr != LISTENING) {
    for (int i = 0; i < 2; i++) {                                    // whiskers
      int y = 33 + i * 5;
      d.drawLine(0, y - i, 9, y + 1, W);
      d.drawLine(127, y - i, 118, y + 1, W);
    }
  }
}

// ---------------------------------------------------------------- bitmap sprite path (non-blocking)
static uint8_t liveLevel(uint8_t src) {
  if (src == spriteplayer::SRC_OUT) return audio::outputLevel();                 // speaker envelope 0..255
  if (src == spriteplayer::SRC_MIC) { uint32_t v = audio::micLevelRms() / 12; return v > 255 ? 255 : (uint8_t)v; }
  return 0;
}

static void spriteUpdate(uint32_t now) {
  const sprites::Clip& c = *g_clip;
  if (g_drawAt && now - g_drawAt < 30) return;                                    // never redraw faster than ~30 fps
  uint8_t f = c.mode == spriteplayer::JITTER ? spriteplayer::frameAtJitter(g_jit, c.frames, c.ms, now - g_exprAt)
                                             : spriteplayer::frameAt(c.frames, c.ms, (spriteplayer::Mode)c.mode, now - g_exprAt, liveLevel(c.levelSource));
  bool capOn = g_caption[0] && (int32_t)(g_captionUntil - now) > 0 && !(c.flags & sprites::FLAG_NO_CAPTION);
  // Only talk to the OLED when something changed: a still frame costs no I2C time at all.
  if (g_drawAt && (int)f == g_lastSpriteFrame && capOn == g_capShown) return;
  g_drawAt = now;
  g_frame++;
  sprites::blit(d.getBuffer(), c, f);                                             // pixels copied unchanged
  if (capOn) {                                                                    // status text is the only thing drawn over art
    d.fillRect(0, 55, OLED_W, 9, K);
    centered(g_caption, 56);
  }
  g_lastSpriteFrame = f;
  g_capShown = capOn;
  d.display();
}

void update(uint32_t now) {
  if (!g_ok) return;
  if (g_clip) { spriteUpdate(now); return; }
  uint32_t every = g_expr == SLEEPING ? 600 : (g_expr == SPEAKING || g_expr == LISTENING) ? 70 : 100;
  if (g_drawAt && now - g_drawAt < every) return;
  g_drawAt = now;
  g_frame++;
  d.clearDisplay();
  switch (g_expr) {
    case BOOT: faceBoot(now); break;
    case IDLE: faceIdle(now); break;
    case HAPPY: faceHappy(); break;
    case EXCITED: faceExcited(); break;
    case LISTENING: faceListening(); break;
    case THINKING: faceThinking(now); break;
    case SPEAKING: faceSpeaking(now); break;
    case SLEEPING: faceSleeping(); break;
    case SURPRISED: faceSurprised(); break;
    case SHY: faceShy(); break;
    case COLD: faceCold(); break;
    case ALARM: faceAlarm(); break;
    case ERROR: faceError(); break;
    case INFO: faceInfo(); break;
    case SLEEPY: faceSleepy(); break;
    case HEATING: faceHeating(); break;
    case TARGET_OK: faceTargetOk(); break;
    case WIFI_CONNECTING: faceWifi(now, false); break;
    case WIFI_OK: faceWifi(now, true); break;
    case CURIOUS: faceCurious(now); break;
    case CONTENT: faceContent(); break;
    case ANGRY: faceAngry(now); break;
    case SAD: faceSad(); break;
    case WAKING: faceWaking(now); break;
    case GENTLE: case MISCHIEVOUS: case ANNOYED: case BASHFUL: case LOW_BATTERY: case CHARGING: faceIdle(now); break;   // these exist as art only
  }
  if (g_cat) catDecor(now);
  if (g_caption[0] && (int32_t)(g_captionUntil - now) > 0) {
    d.fillRect(0, 55, OLED_W, 9, K);
    centered(g_caption, 56);
  }
  d.display();
}

}  // namespace display
