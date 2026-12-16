#pragma once
// Bitmap sprite animations for the 128x64 1-bit OLED. The ART is external: it is imported from
// assets/expressions/ by tools/expressions/import_sprites.py, which writes sprites_data.h.
// Nothing here changes a pixel of the art: a frame is copied into the display buffer as-is.
#include <Arduino.h>
#include "sprite_player.h"

namespace sprites {

static const size_t FRAME_BYTES = 128 * 64 / 8;   // SSD1306 native buffer: 8 vertical pixels per byte, 1024 bytes

struct Clip {
  const char* name;                // matches display::exprName(), e.g. "happy"
  uint8_t frames;
  uint8_t mode;                    // spriteplayer::Mode
  uint8_t levelSource;             // spriteplayer::LevelSource (LEVEL mode only)
  uint8_t flags;                   // FLAG_*
  const uint16_t* ms;              // per-frame duration
  const uint8_t* const* data;      // frames x FRAME_BYTES, in flash
};
static const uint8_t FLAG_NO_CAPTION = 1;
static const uint8_t FLAG_RESERVED = 2;     // art delivered for hardware that does not exist yet (low battery, charging)   // the art owns the bottom rows: never draw the caption text over it

const Clip* find(const char* name);   // nullptr when no art was imported for that expression
size_t count();
const Clip* at(size_t i);
void blit(uint8_t* displayBuffer, const Clip& c, uint8_t frame);

}  // namespace sprites
