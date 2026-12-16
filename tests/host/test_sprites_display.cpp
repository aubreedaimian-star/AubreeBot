// End-to-end: REAL display.cpp + REAL sprites.cpp + a generated sprites_data.h. Writes the raw
// 1024-byte display buffer after scripted updates so test_sprites.py can compare it byte for byte.
#include "Arduino.h"
#include <cstdio>
#include <cstdlib>
#include "display.h"
#include "audio.h"
#include "environment.h"
#include "settings.h"
uint8_t g_page[1024];
int g_displayCalls = 0;
static int g_out = 0, g_mic = 0;
namespace audio { uint16_t micLevelRms() { return (uint16_t)g_mic; } uint8_t outputLevel() { return (uint8_t)g_out; } }
namespace env { Reading read() { Reading r{}; r.valid = true; r.tempC = 21; r.humidity = 45; return r; } }
namespace settings { static Settings s; Settings& get() { return s; } }
static void snap(const char* dir, const char* name) {
  char p[256]; snprintf(p, sizeof p, "%s/%s.bin", dir, name);
  FILE* f = fopen(p, "wb"); fwrite(g_page, 1, 1024, f); fclose(f);
}
int main(int argc, char** argv) {
  const char* dir = argv[1];
  using namespace display;
  begin();
  // happy: frames 0,1,2 at 100/50/200 ms, loop. setExpr stamps millis() as the start, so use relative times.
  setExpr(HAPPY);
  uint32_t t0 = millis();
  update(t0 + 10);  snap(dir, "happy_f0");
  int calls = g_displayCalls;
  update(t0 + 60);                                  // still frame 0: must NOT touch the OLED
  printf("redraws_on_same_frame=%d\n", g_displayCalls - calls);
  update(t0 + 120); snap(dir, "happy_f1");
  update(t0 + 200); snap(dir, "happy_f2");
  update(t0 + 360); snap(dir, "happy_f0_again");    // 350 ms = loop length
  // caption over art: only the bottom rows may change
  caption("HELLO", 2000);
  update(t0 + 400); snap(dir, "happy_caption");
  update(t0 + 2600); snap(dir, "happy_caption_gone");   // caption expired -> original art again
  // level clip: speaking driven by the output level
  setExpr(SPEAKING);
  uint32_t t1 = t0 + 3000;
  g_out = 0;   update(t1 + 100); snap(dir, "speak_l0");
  g_out = 200; update(t1 + 200); snap(dir, "speak_l3");
  // once clip
  setExpr(SLEEPING);
  update(t1 + 300 + 5000); snap(dir, "sleep_end");
  // an expression WITHOUT art must still use the drawn face
  setExpr(SURPRISED);
  update(t1 + 6000); snap(dir, "surprised_drawn");
  printf("sprite_active_for_surprised=%d\n", (int)spriteActive());
  return 0;
}
