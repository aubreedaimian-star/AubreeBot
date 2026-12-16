#pragma once
// Pure (hardware-free) timeline logic for the bitmap-sprite expression player. No Arduino includes,
// so it is unit-tested on the PC. The player is NON-BLOCKING: it never waits; it only answers
// "which frame should be on screen at this moment?" from a start time and the current time.
#include <stdint.h>

namespace spriteplayer {

enum Mode : uint8_t {
  LOOP = 0,       // 0,1,2..n-1,0,1,...
  ONCE = 1,       // plays once, then holds the last frame
  PINGPONG = 2,   // 0..n-1..1,0..  (the end frames are not doubled)
  LEVEL = 3       // frame chosen from a live 0..255 level (e.g. the speaking mouth), not from time
};
enum LevelSource : uint8_t { SRC_NONE = 0, SRC_OUT = 1, SRC_MIC = 2 };

static const uint16_t MIN_FRAME_MS = 20;   // a 0 ms duration in the art file must not freeze or spin the player

inline uint16_t dur(const uint16_t* ms, uint8_t i) { return ms[i] < MIN_FRAME_MS ? MIN_FRAME_MS : ms[i]; }

// total length of one forward pass
inline uint32_t total(uint8_t n, const uint16_t* ms) {
  uint32_t t = 0;
  for (uint8_t i = 0; i < n; i++) t += dur(ms, i);
  return t;
}

// elapsed: ms since the clip started. level: 0..255 (LEVEL mode only). done is set true when a ONCE clip has finished.
inline uint8_t frameAt(uint8_t n, const uint16_t* ms, Mode mode, uint32_t elapsed, uint8_t level, bool* done = nullptr) {
  if (done) *done = false;
  if (n <= 1) return 0;
  if (mode == LEVEL) {
    uint32_t i = (uint32_t)level * n / 256u;
    return (uint8_t)(i >= n ? n - 1 : i);
  }
  if (mode == ONCE) {
    uint32_t t = 0;
    for (uint8_t i = 0; i < n; i++) {
      t += dur(ms, i);
      if (elapsed < t) return i;
    }
    if (done) *done = true;
    return n - 1;
  }
  if (mode == PINGPONG) {
    uint8_t steps = (uint8_t)(2 * n - 2);                 // forward n frames, then n-2 back
    uint32_t per = 0;
    for (uint8_t k = 0; k < steps; k++) per += dur(ms, k < n ? k : (uint8_t)(steps - k));
    uint32_t t = elapsed % per, acc = 0;
    for (uint8_t k = 0; k < steps; k++) {
      uint8_t f = k < n ? k : (uint8_t)(steps - k);
      acc += dur(ms, f);
      if (t < acc) return f;
    }
    return 0;
  }
  uint32_t per = total(n, ms);                            // LOOP
  uint32_t t = elapsed % per, acc = 0;
  for (uint8_t i = 0; i < n; i++) {
    acc += dur(ms, i);
    if (t < acc) return i;
  }
  return 0;
}

}  // namespace spriteplayer
