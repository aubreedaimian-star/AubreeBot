#!/usr/bin/env python3
"""Stages the delivered art package (assets/vendor/robot_oled_v21) into assets/expressions/<firmware name>/ .

It only COPIES the PNG frames byte for byte and writes clip.json from the package's manifest.json
(durations + loop flag). No pixel is touched. The asset names differ from some existing Mood IDs, so this
file holds the one place where the package names are mapped to the firmware's expression names:

  package name     -> firmware expression (Mood ID)
  cuddle (撒娇)    -> shy        (the existing "shy" Mood is the cuddly > < face; Mood IDs are not renamed)
  shy (害羞)       -> bashful    (new Mood ID)
  sleep            -> sleeping
  target_reached   -> target_ok
  connecting       -> wifi_connecting
  connected        -> wifi_ok
  everything else keeps its name (gentle, mischievous, annoyed are new Mood IDs)

low_battery and charging are RESERVED art (manifest hardware_gate = true): they are imported but nothing in the
firmware may show them, because the robot has no battery or charger sensing.
"""
import json, os, shutil, sys, tempfile, zipfile

here = os.path.dirname(os.path.abspath(__file__))
repo = os.path.abspath(os.path.join(here, "..", ".."))
zip_path = os.path.join(repo, "assets", "vendor", "robot_oled_assets_v21.zip")   # the delivered package, untouched
src = None
dst = os.path.join(repo, "assets", "expressions")

MAP = {"cuddle": "shy", "shy": "bashful", "sleep": "sleeping", "target_reached": "target_ok",
       "connecting": "wifi_connecting", "connected": "wifi_ok"}

# Timing-only override: the idle face blinks at random intervals instead of on a fixed metronome (frames/pixels unchanged).
MODE_OVERRIDE = {"idle": "jitter"}

def main():
    global src
    tmp = tempfile.mkdtemp()
    zipfile.ZipFile(zip_path).extractall(tmp)
    src = os.path.join(tmp, "robot_oled_v21")
    man = json.load(open(os.path.join(src, "manifest.json"), encoding="utf-8"))
    for d in os.listdir(dst):                       # start clean so removed art does not linger
        p = os.path.join(dst, d)
        if os.path.isdir(p) and not d.startswith((".", "_")):
            shutil.rmtree(p)
    n = 0
    for name, a in man["animations"].items():
        fw = MAP.get(name, name)
        files = sorted(f for f in os.listdir(os.path.join(src, "bitmaps", name)) if f.endswith(".png"))
        if len(files) != a["frame_count"] or len(a["durations_ms"]) != a["frame_count"]:
            sys.exit(f"{name}: manifest says {a['frame_count']} frames, folder has {len(files)}")
        out = os.path.join(dst, fw)
        os.makedirs(out)
        for f in files:
            shutil.copyfile(os.path.join(src, "bitmaps", name, f), os.path.join(out, f))
        clip = {"mode": MODE_OVERRIDE.get(fw, "loop" if a["loop"] else "once"),
                "frames": [{"file": f, "ms": ms} for f, ms in zip(files, a["durations_ms"])],
                "source_name": name, "hardware_gate": bool(a.get("hardware_gate", False))}
        json.dump(clip, open(os.path.join(out, "clip.json"), "w", encoding="utf-8"), indent=1)
        n += len(files)
        print(f"{name:15s} -> {fw:16s} {len(files)} frames")
    print("staged", n, "frames")

if __name__ == "__main__":
    main()
