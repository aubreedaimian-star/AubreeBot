# Expression art (bitmap sprites)

The robot's OLED faces can be played from **externally designed 128x64, 1-bit bitmap animations**.
The firmware never redraws, resizes or edits this art: each frame is copied to the display exactly as designed.
An expression with no art here keeps using the built-in drawn face, so art can be added one expression at a time.

## Folder layout

```
assets/expressions/
  happy/
    00.png  01.png  02.png        <- frames, played in file-name order
    clip.json                      <- optional timing / mode
  sleeping/
    00.png
  ...
```

The folder name is the expression name. Valid names:
`boot idle happy excited listening thinking speaking sleeping surprised shy cold alarm error info sleepy heating target_ok wifi_connecting wifi_ok curious content angry sad waking gentle mischievous annoyed bashful low_battery charging`
(the same names the Mood buttons and `/api/expression` already use).

## Frame requirements (the importer rejects anything else)

| Rule | Why |
|---|---|
| exactly **128 x 64** px | nothing is ever resized, cropped or padded |
| pure **black / white** pixels | no anti-aliasing, no dithering; grey is an error unless you pass `--threshold N` |
| white = pixel **ON** | the OLED lights white pixels. `--invert` only if the whole set is drawn the other way round |
| transparent = black | alpha < 128 counts as unlit |
| max 64 frames per expression | flash/RAM budget (each unique frame is 1 KB of flash) |

Identical frames are stored once, so holding a pose costs nothing extra.

## clip.json (optional)

```json
{
  "mode": "loop",
  "frames": [
    { "file": "00.png", "ms": 1800 },
    { "file": "01.png", "ms": 60 },
    { "file": "02.png", "ms": 60 }
  ],
  "no_caption": false
}
```

* `mode`: `loop` (default), `once` (plays, then holds the last frame), `pingpong`, or `level`.
* `level`: the frame is chosen from a live level instead of time - frame 0 = quiet ... last frame = loud.
  Set `"level_source": "out"` (the robot's own voice, e.g. for `speaking` mouth shapes) or `"mic"` (what it hears, for `listening`).
* `ms`: per-frame time. Without `frames`, `"fps": 10` gives every file the same time. Without clip.json: 100 ms per frame, loop.
  Durations under 20 ms are raised to 20 ms. A single still frame needs no timing at all.
* `no_caption`: the robot normally shows short status text (e.g. "STOPPED", "WAKE UP") in the bottom 9 pixel rows
  over any face. Set `true` if the art owns those rows and the text must never cover them.

Timing note: the OLED is on the shared I2C bus at 100 kHz, so a full redraw takes roughly 90-100 ms. Frames shorter
than that are shown late/skipped; design key poses for ~100 ms or longer (or raise the bus speed after testing).

## Import

```
python tools/expressions/import_sprites.py            # writes firmware/CompanionRobot/sprites_data.h
python tools/expressions/import_sprites.py --check    # validate only
```

Then rebuild/upload the robot firmware. Serial command `sprites` lists what was imported.
Replace one expression's art by replacing its folder and re-running the importer - no firmware code changes.

## Current art: robot_oled_v21 (delivered pack)

The 25 animations / 108 frames in this folder come from `assets/vendor/robot_oled_v21` through
`tools/expressions/stage_v21.py` (a byte-for-byte copy of the PNGs plus durations/loop from its manifest.json),
then `tools/expressions/import_sprites.py` generates `firmware/CompanionRobot/sprites_data.h`.
`tests/host/test_v21_assets.py` proves PNG == package header == firmware data for every frame.

Package name -> firmware expression (Mood IDs were not renamed):

| package | firmware / Mood ID | | package | firmware / Mood ID |
|---|---|---|---|---|
| cuddle (撒娇) | `shy` | | shy (害羞) | `bashful` (new) |
| sleep | `sleeping` | | target_reached | `target_ok` |
| connecting | `wifi_connecting` | | connected | `wifi_ok` |
| gentle, mischievous, annoyed | same name (new Mood IDs) | | all others | same name |

`low_battery` and `charging` are **reserved art**: they are compiled in but the firmware refuses to show them
(the robot has no battery or charger sensing). `cold`, `alarm`, `error`, `info`, `boot` have no art in the pack and keep their drawn faces.
`waking` plays once, then the robot returns to whatever it was doing.

Note: the per-expression PNG folders are generated, not stored in git. Run `python tools/expressions/stage_v21.py`
then `python tools/expressions/import_sprites.py` to recreate them and regenerate `sprites_data.h`
(the committed `sprites_data.h` is already up to date).
