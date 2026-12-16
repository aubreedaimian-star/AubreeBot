"""The offline voice clips must match the firmware's phrase enum and caption text (order and wording)."""
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[2]
fw = root / "firmware" / "CompanionRobot"
sys.path.insert(0, str(root / "tools"))
import make_offline_voices as m  # noqa: E402

name = re.search(r'#define\s+OWNER_NAME\s+"([^"]*)"', (fw / "config.h").read_text()).group(1)
src = (fw / "sounds.cpp").read_text()
start = src.index("TEXT[PHRASE_COUNT] = {")
body = src[start + 22: src.index("};", start)].replace("OWNER_NAME", f'"{name}"')
texts = ["".join(re.findall(r'"((?:[^"\\]|\\.)*)"', ln)) for ln in body.split("\n") if '"' in ln]
hdr = (fw / "sounds.h").read_text()
enum = re.findall(r"^\s+([A-Z_0-9]+),", hdr[hdr.index("enum Phrase"): hdr.index("PHRASE_COUNT")], re.M)
script = [(n, t.format(name=name)) for n, t in m.PHRASES]
ok = [n.upper() for n, _ in script] == enum and [t for _, t in script] == texts
print(f"phrase table check: {len(enum)} phrases, {'OK' if ok else 'MISMATCH'}")
sys.exit(0 if ok else 1)
