// Host tests for the pure sprite timeline logic (sprite_player.h).
#include <cstdio>
#include "sprite_player.h"
using namespace spriteplayer;
static int pass = 0, fail = 0;
#define CHECK(c) do { if (c) pass++; else { fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
int main() {
  const uint16_t ms[4] = {100, 50, 200, 0};      // last one is 0: must be clamped, never freeze
  bool done;
  // LOOP: 0..99 -> 0, 100..149 -> 1, 150..349 -> 2, 350..369 -> 3 (clamped to 20 ms), then wraps
  CHECK(frameAt(4, ms, LOOP, 0, 0) == 0 && frameAt(4, ms, LOOP, 99, 0) == 0);
  CHECK(frameAt(4, ms, LOOP, 100, 0) == 1 && frameAt(4, ms, LOOP, 149, 0) == 1);
  CHECK(frameAt(4, ms, LOOP, 150, 0) == 2 && frameAt(4, ms, LOOP, 349, 0) == 2);
  CHECK(frameAt(4, ms, LOOP, 350, 0) == 3 && frameAt(4, ms, LOOP, 369, 0) == 3);
  CHECK(frameAt(4, ms, LOOP, 370, 0) == 0 && frameAt(4, ms, LOOP, 370 * 1000 + 120, 0) == 1);
  // very large elapsed (millis near 2^32) must not misbehave
  CHECK(frameAt(4, ms, LOOP, 4294967295u, 0) < 4);
  // ONCE: plays through, holds the last frame, reports done
  CHECK(frameAt(4, ms, ONCE, 0, 0, &done) == 0 && !done);
  CHECK(frameAt(4, ms, ONCE, 360, 0, &done) == 3 && !done);
  CHECK(frameAt(4, ms, ONCE, 370, 0, &done) == 3 && done);
  CHECK(frameAt(4, ms, ONCE, 99999, 0, &done) == 3 && done);
  // PINGPONG over 3 frames {100,100,100}: 0,1,2,1,0,1,2...
  const uint16_t p3[3] = {100, 100, 100};
  CHECK(frameAt(3, p3, PINGPONG, 0, 0) == 0 && frameAt(3, p3, PINGPONG, 100, 0) == 1);
  CHECK(frameAt(3, p3, PINGPONG, 200, 0) == 2 && frameAt(3, p3, PINGPONG, 300, 0) == 1);
  CHECK(frameAt(3, p3, PINGPONG, 400, 0) == 0 && frameAt(3, p3, PINGPONG, 500, 0) == 1);
  // LEVEL: frame comes from the live level, time is ignored
  const uint16_t l4[4] = {100, 100, 100, 100};
  CHECK(frameAt(4, l4, LEVEL, 12345, 0) == 0 && frameAt(4, l4, LEVEL, 0, 63) == 0);
  CHECK(frameAt(4, l4, LEVEL, 0, 64) == 1 && frameAt(4, l4, LEVEL, 0, 128) == 2);
  CHECK(frameAt(4, l4, LEVEL, 0, 192) == 3 && frameAt(4, l4, LEVEL, 0, 255) == 3);
  // degenerate clips
  CHECK(frameAt(1, l4, LOOP, 5000, 0) == 0 && frameAt(0, l4, LOOP, 5000, 0) == 0);
  const uint16_t z[2] = {0, 0};
  CHECK(frameAt(2, z, LOOP, 0, 0) == 0 && frameAt(2, z, LOOP, 20, 0) == 1 && frameAt(2, z, LOOP, 40, 0) == 0);
  CHECK(total(4, ms) == 370);
  printf("sprite player: %d passed, %d failed\n", pass, fail);
  return fail ? 1 : 0;
}
