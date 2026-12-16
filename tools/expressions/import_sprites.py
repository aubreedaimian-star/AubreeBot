#!/usr/bin/env python3
"""Imports externally designed 128x64 1-bit expression art into firmware/CompanionRobot/sprites_data.h.

  python tools/expressions/import_sprites.py                # assets/expressions -> sprites_data.h
  python tools/expressions/import_sprites.py --check        # validate only, write nothing

Rules (so the art is never altered):
  * every frame must be EXACTLY 128x64 px - nothing is ever resized, cropped, padded or re-sampled;
  * pixels must already be 1-bit (pure black / pure white). Grey or anti-aliased art is REJECTED unless you
    pass --threshold N (explicit, global, and printed); there is no dithering;
  * transparent pixels (alpha < 128) count as black (unlit);
  * white (lit) = pixel ON on the OLED. Use --invert only if the whole art set was drawn the other way round;
  * identical frames are stored once in flash.
Folder layout:  assets/expressions/<expression>/NN.png  [+ clip.json]   (see assets/expressions/README.md)
"""
import argparse, hashlib, json, os, re, sys

W, H = 128, 64
FRAME_BYTES = W * H // 8
MODES = {"loop": 0, "once": 1, "pingpong": 2, "level": 3, "jitter": 4}
SRC = {"none": 0, "out": 1, "mic": 2}
DEFAULT_MS = 100


def known_names(repo):
    """Expression names exactly as the firmware knows them (display.cpp exprName table)."""
    src = open(os.path.join(repo, "firmware", "CompanionRobot", "display.cpp"), encoding="utf-8").read()
    m = re.search(r"exprName\(Expr e\)\s*\{\s*static const char\* n\[\] = \{(.*?)\};", src, re.S)
    if not m:
        sys.exit("cannot find the exprName table in display.cpp")
    return re.findall(r'"([a-z_0-9]+)"', m.group(1))


def load_frame(path, threshold, invert):
    from PIL import Image
    im = Image.open(path)
    if im.size != (W, H):
        raise ValueError(f"{path}: size is {im.size[0]}x{im.size[1]}, must be exactly {W}x{H} (the importer never resizes)")
    im = im.convert("RGBA")
    px = im.load()
    bits = [[0] * W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            r, g, b, a = px[x, y]
            if a < 128:
                v = 0
            else:
                lum = (r * 299 + g * 587 + b * 114) // 1000
                if threshold is None:
                    if lum not in (0, 255):
                        raise ValueError(f"{path}: pixel ({x},{y}) is grey ({lum}); the art must be pure black/white "
                                         f"(or pass --threshold N to binarise explicitly)")
                    v = 1 if lum == 255 else 0
                else:
                    v = 1 if lum >= threshold else 0
            bits[y][x] = (v ^ 1) if invert else v
    return bits


def to_page_bytes(bits):
    """SSD1306 native buffer order: byte index = x + (y // 8) * 128, bit (y % 8), LSB = top pixel."""
    buf = bytearray(FRAME_BYTES)
    for y in range(H):
        for x in range(W):
            if bits[y][x]:
                buf[x + (y // 8) * W] |= 1 << (y % 8)
    return bytes(buf)


def read_clip(folder, name):
    files = sorted(f for f in os.listdir(folder) if f.lower().endswith(".png"))
    cj = os.path.join(folder, "clip.json")
    mode, src, flags, frames = "loop", "none", 0, None
    if os.path.exists(cj):
        j = json.load(open(cj, encoding="utf-8"))
        mode = j.get("mode", "loop")
        src = j.get("level_source", "none")
        if j.get("no_caption"):
            flags |= 1
        if j.get("hardware_gate"):
            flags |= 2
        if "frames" in j:
            frames = [(f["file"], int(f.get("ms", DEFAULT_MS))) for f in j["frames"]]
        elif "fps" in j:
            frames = [(f, int(round(1000 / float(j["fps"])))) for f in files]
    if frames is None:
        frames = [(f, DEFAULT_MS) for f in files]
    if mode not in MODES:
        raise ValueError(f"{name}: unknown mode '{mode}' (loop, once, pingpong, level, jitter)")
    if src not in SRC:
        raise ValueError(f"{name}: unknown level_source '{src}' (none, out, mic)")
    if mode == "level" and src == "none":
        raise ValueError(f"{name}: mode 'level' needs level_source 'out' (speaker level) or 'mic'")
    if not frames:
        raise ValueError(f"{name}: no frames")
    if len(frames) > 64:
        raise ValueError(f"{name}: {len(frames)} frames (max 64)")
    for f, ms in frames:
        if not os.path.exists(os.path.join(folder, f)):
            raise ValueError(f"{name}: frame file '{f}' listed in clip.json does not exist")
        if not (0 <= ms <= 60000):
            raise ValueError(f"{name}: frame '{f}' duration {ms} ms out of range")
    return MODES[mode], SRC[src], flags, frames


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.abspath(os.path.join(here, "..", ".."))
    ap.add_argument("--assets", default=os.path.join(repo, "assets", "expressions"))
    ap.add_argument("--out", default=os.path.join(repo, "firmware", "CompanionRobot", "sprites_data.h"))
    ap.add_argument("--report", default=None, help="write a JSON report (frame hashes) here")
    ap.add_argument("--threshold", type=int, default=None, help="binarise grey art at this level (0-255); default: reject grey")
    ap.add_argument("--invert", action="store_true")
    ap.add_argument("--check", action="store_true", help="validate only")
    ap.add_argument("--names", default=None, help="(tests) comma-separated expression names instead of reading display.cpp")
    a = ap.parse_args()

    names = a.names.split(",") if a.names else known_names(repo)
    clips = []
    if os.path.isdir(a.assets):
        for d in sorted(os.listdir(a.assets)):
            folder = os.path.join(a.assets, d)
            if not os.path.isdir(folder) or d.startswith((".", "_")):
                continue
            if d not in names:
                sys.exit(f"ERROR: folder '{d}' is not an expression name. Valid: {', '.join(names)}")
            mode, src, flags, frames = read_clip(folder, d)
            data = []
            for f, ms in frames:
                bits = load_frame(os.path.join(folder, f), a.threshold, a.invert)
                data.append((to_page_bytes(bits), ms, f))
            clips.append((d, mode, src, flags, data))

    uniq, order = {}, []
    for _, _, _, _, data in clips:
        for b, _, _ in data:
            if b not in uniq:
                uniq[b] = len(order)
                order.append(b)
    total_frames = sum(len(c[4]) for c in clips)
    print(f"{len(clips)} clip(s), {total_frames} frame(s), {len(order)} unique -> {len(order) * FRAME_BYTES} bytes of flash")
    for name, mode, src, flags, data in clips:
        print(f"  {name:16s} {len(data):2d} frames  mode={[k for k, v in MODES.items() if v == mode][0]}"
              f"{'' if not src else ' level=' + [k for k, v in SRC.items() if v == src][0]}  {sum(ms for _, ms, _ in data)} ms")
    if a.check:
        print("check OK (nothing written)")
        return

    L = ["#pragma once",
         "// GENERATED by tools/expressions/import_sprites.py - do not edit by hand.",
         "// Source art: assets/expressions/. Frames are SSD1306 page-order bytes, copied to the display unchanged.",
         '#include "sprites.h"', "namespace sprites {"]
    for i, b in enumerate(order):
        L.append(f"static const uint8_t PROGMEM kFrame{i}[{FRAME_BYTES}] = {{")
        for r in range(0, FRAME_BYTES, 32):
            L.append("  " + ",".join(f"0x{v:02X}" for v in b[r:r + 32]) + ",")
        L.append("};")
    for ci, (name, mode, src, flags, data) in enumerate(clips):
        L.append(f"static const uint16_t kMs{ci}[] = {{{','.join(str(ms) for _, ms, _ in data)}}};")
        L.append(f"static const uint8_t* const kData{ci}[] = {{{','.join('kFrame%d' % uniq[b] for b, _, _ in data)}}};")
    L.append(f"static const size_t kClipCount = {len(clips)};")
    if clips:
        L.append("static const Clip kClips[] = {")
        for ci, (name, mode, src, flags, data) in enumerate(clips):
            L.append(f'  {{"{name}", {len(data)}, {mode}, {src}, {flags}, kMs{ci}, kData{ci}}},')
        L.append("};")
    else:
        L.append('static const Clip kClips[1] = {{"", 0, 0, 0, 0, nullptr, nullptr}};   // placeholder: no art imported')
    L.append("}")
    open(a.out, "w", encoding="utf-8", newline="\n").write("\n".join(L) + "\n")
    if a.report:
        rep = {n: [{"file": f, "ms": ms, "sha256": hashlib.sha256(b).hexdigest()} for b, ms, f in data] for n, _, _, _, data in clips}
        json.dump(rep, open(a.report, "w"), indent=1)
    print("wrote", a.out)


if __name__ == "__main__":
    try:
        main()
    except ValueError as e:
        sys.exit("ERROR: " + str(e))
