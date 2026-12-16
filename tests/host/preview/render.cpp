// Renders the REAL display.cpp faces into PBM frames (text is not drawn). Usage: render <outdir>
#include "Arduino.h"
#include <cstdio>
#include <cstdlib>
#include "../../../firmware/CompanionRobot/display.h"
#include "../../../firmware/CompanionRobot/audio.h"
#include "../../../firmware/CompanionRobot/environment.h"
#include "../../../firmware/CompanionRobot/settings.h"
uint8_t g_page[1024];
int g_displayCalls = 0;
namespace audio { uint16_t micLevelRms() { return 1200; } uint8_t outputLevel() { return 120; } }
namespace env { Reading read() { Reading r{}; r.valid = true; r.tempC = 21; r.humidity = 45; return r; } }
static void dump(const char* dir, const char* name, int scale = 1) {
  char p[256]; snprintf(p, sizeof p, "%s/%s.pgm", dir, name); FILE* f = fopen(p, "wb");
  fprintf(f, "P5\n128 64\n255\n"); for (int y = 0; y < 64; y++) for (int x = 0; x < 128; x++) fputc((g_page[x + (y / 8) * 128] >> (y & 7)) & 1 ? 255 : 0, f); fclose(f);
}

int main(int argc, char** argv) {
  const char* dir = argc > 1 ? argv[1] : "/tmp/faces";
  display::begin(); display::setCat(getenv("CAT") != nullptr);
  using namespace display;
  Expr all[] = {CURIOUS, CONTENT, ANGRY, SAD, WAKING, IDLE, HAPPY, EXCITED, LISTENING, THINKING, SPEAKING, SLEEPING, SLEEPY, SURPRISED, SHY, COLD, ALARM, ERROR, HEATING, TARGET_OK, WIFI_CONNECTING, WIFI_OK, GENTLE, MISCHIEVOUS, ANNOYED, BASHFUL};
  for (Expr e : all) {
    for (int k = 0; k < 4; k++) {            // four animation frames per expression
      setExpr(e);
      uint32_t t = 10000 + k * 450;
      update(t + 1000 * (k + 1));
      char n[64]; snprintf(n, sizeof n, "%s_%d", exprName(e), k); dump(dir, n);
    }
    setExpr(BOOT);
  }
  for (int v = 0; v < 2; v++) { setExpr(IDLE); update(v ? 12800 : 9300 + 20000); char n[32]; snprintf(n, sizeof n, "idlevar_%d", v); dump(dir, n); setExpr(BOOT); }
  return 0;
}
namespace settings { static Settings s; Settings& get() { return s; } }
