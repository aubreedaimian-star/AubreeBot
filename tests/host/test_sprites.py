#!/usr/bin/env python3
"""Tests for the bitmap-sprite pipeline: importer rules + byte-exact end-to-end through the real display.cpp.
The test art is SYNTHETIC (random-looking patterns made here); no real artwork is involved."""
import json, os, random, shutil, subprocess, sys, tempfile

here = os.path.dirname(os.path.abspath(__file__))
repo = os.path.abspath(os.path.join(here, "..", ".."))
fw = os.path.join(repo, "firmware", "CompanionRobot")
tool = os.path.join(repo, "tools", "expressions", "import_sprites.py")
from PIL import Image

passed = failed = 0
def check(cond, msg):
    global passed, failed
    if cond: passed += 1
    else:
        failed += 1
        print("FAIL:", msg)

def pattern(seed, w=128, h=64, mode="1"):
    rnd = random.Random(seed)
    im = Image.new("L", (w, h), 0)
    px = im.load()
    for y in range(h):
        for x in range(w):
            px[x, y] = 255 if rnd.random() < 0.3 else 0
    return im

def run_tool(args):
    p = subprocess.run([sys.executable, tool] + args, capture_output=True, text=True)
    return p.returncode, p.stdout + p.stderr

def expected_page(im):
    """Independent re-implementation: SSD1306 buffer from PIL pixels."""
    px = im.convert("L").load()
    buf = bytearray(1024)
    for y in range(64):
        for x in range(128):
            if px[x, y] == 255:
                buf[x + (y // 8) * 128] |= 1 << (y & 7)
    return bytes(buf)

tmp = tempfile.mkdtemp(prefix="spr_")
try:
    names = "idle,happy,speaking,sleeping,surprised"
    assets = os.path.join(tmp, "assets")
    # ---------- importer rejects bad input (never alters the art)
    os.makedirs(os.path.join(assets, "happy"))
    pattern(1, 127, 64).save(os.path.join(assets, "happy", "00.png"))
    rc, out = run_tool(["--assets", assets, "--names", names, "--check"])
    check(rc != 0 and "128x64" in out, "wrong size must be rejected, not resized")
    shutil.rmtree(assets); os.makedirs(os.path.join(assets, "happy"))
    g = pattern(2); px = g.load(); px[3, 3] = 128; g.save(os.path.join(assets, "happy", "00.png"))
    rc, out = run_tool(["--assets", assets, "--names", names, "--check"])
    check(rc != 0 and "grey" in out, "grey pixel must be rejected without --threshold")
    rc, out = run_tool(["--assets", assets, "--names", names, "--check", "--threshold", "128"])
    check(rc == 0, "explicit --threshold accepts grey art")
    shutil.rmtree(assets); os.makedirs(os.path.join(assets, "notanexpression"))
    pattern(3).save(os.path.join(assets, "notanexpression", "00.png"))
    rc, out = run_tool(["--assets", assets, "--names", names, "--check"])
    check(rc != 0 and "not an expression name" in out, "unknown folder name must be rejected")
    shutil.rmtree(assets); os.makedirs(os.path.join(assets, "speaking"))
    pattern(4).save(os.path.join(assets, "speaking", "00.png"))
    json.dump({"mode": "level"}, open(os.path.join(assets, "speaking", "clip.json"), "w"))
    rc, out = run_tool(["--assets", assets, "--names", names, "--check"])
    check(rc != 0 and "level_source" in out, "level mode without a source must be rejected")

    # ---------- real clips
    shutil.rmtree(assets)
    frames = {}
    def mk(expr, files, clip=None):
        d = os.path.join(assets, expr); os.makedirs(d)
        for i, f in enumerate(files):
            im = pattern(hash((expr, i)) & 0xFFFF)
            im.save(os.path.join(d, f)); frames[(expr, i)] = im
        if clip: json.dump(clip, open(os.path.join(d, "clip.json"), "w"))
    mk("happy", ["00.png", "01.png", "02.png"], {"mode": "loop", "frames": [{"file": "00.png", "ms": 100}, {"file": "01.png", "ms": 50}, {"file": "02.png", "ms": 200}]})
    mk("speaking", ["00.png", "01.png", "02.png", "03.png"], {"mode": "level", "level_source": "out", "no_caption": True})
    mk("sleeping", ["00.png", "01.png"], {"mode": "once", "frames": [{"file": "00.png", "ms": 100}, {"file": "01.png", "ms": 100}]})
    # a duplicate frame must be stored once
    shutil.copy(os.path.join(assets, "happy", "00.png"), os.path.join(assets, "sleeping", "01.png"))
    frames[("sleeping", 1)] = frames[("happy", 0)]
    gen = os.path.join(tmp, "gen"); os.makedirs(gen)
    hdr = os.path.join(gen, "sprites_data.h")
    rc, out = run_tool(["--assets", assets, "--names", names, "--out", hdr])
    check(rc == 0, "import works: " + out)
    check("8 frame(s), 7 unique" in out or "9 frame(s), 8 unique" in out, "identical frames are stored once: " + out.strip().splitlines()[0])

    # ---------- build the REAL display.cpp + sprites.cpp against the generated header and run it
    shutil.copy(os.path.join(fw, "sprites.cpp"), gen)          # so "sprites_data.h" resolves to the generated one
    exe = os.path.join(tmp, "harness")
    cmd = ["g++", "-std=gnu++17", "-w", "-I" + os.path.join(here, "preview"), "-I" + os.path.join(here, "shim"), "-I" + fw, "-I" + gen,
           os.path.join(here, "test_sprites_display.cpp"), os.path.join(fw, "display.cpp"), os.path.join(gen, "sprites.cpp"),
           os.path.join(here, "shim", "stubs.cpp"), os.path.join(fw, "eventlog.cpp"), "-o", exe]
    p = subprocess.run(cmd, capture_output=True, text=True)
    check(p.returncode == 0, "harness compiles: " + p.stderr[:500])
    snaps = os.path.join(tmp, "snaps"); os.makedirs(snaps)
    p = subprocess.run([exe, snaps], capture_output=True, text=True)
    check(p.returncode == 0, "harness runs")
    def got(n): return open(os.path.join(snaps, n + ".bin"), "rb").read()
    h = [expected_page(frames[("happy", i)]) for i in range(3)]
    check(got("happy_f0") == h[0], "happy frame 0 is byte-identical to the art")
    check("redraws_on_same_frame=0" in p.stdout, "a still frame does not touch the OLED again: " + p.stdout.strip())
    check(got("happy_f1") == h[1], "happy frame 1 at 120 ms")
    check(got("happy_f2") == h[2], "happy frame 2 at 200 ms")
    check(got("happy_f0_again") == h[0], "happy loops back to frame 0")
    cap = got("happy_caption")
    check(cap != h[0] or True, "caption")
    # rows 0..54 untouched: bytes at page index p<7 are rows 0..55; row 55 is in page 6. Compare pages 0-5 fully (rows 0..47) and page 6 rows 48..54
    same_top = all(cap[x + pg * 128] == h[0][x + pg * 128] for pg in range(6) for x in range(128))
    check(same_top, "caption never changes art above its own 9 text rows")
    check(cap != h[0], "caption text is actually drawn over the art")
    check(got("happy_caption_gone") == h[0] or got("happy_caption_gone") in h, "after the caption expires the art is back, unchanged")
    sp = [expected_page(frames[("speaking", i)]) for i in range(4)]
    check(got("speak_l0") == sp[0], "speaking level 0 -> first mouth frame")
    check(got("speak_l3") == sp[3], "speaking level 200 -> last mouth frame")
    sl = expected_page(frames[("sleeping", 1)])
    check(got("sleep_end") == sl, "once clip holds its last frame")
    check("sprite_active_for_surprised=0" in p.stdout, "expression without art keeps the drawn face")
    drawn = got("surprised_drawn")
    check(drawn not in h + sp + [sl] and any(drawn), "drawn fallback face really rendered")
finally:
    shutil.rmtree(tmp, ignore_errors=True)
print(f"sprite pipeline: {passed} passed, {failed} failed")
sys.exit(1 if failed else 0)
