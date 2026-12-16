"""Generate firmware/CompanionRobot/phrases_audio.h: the scripted phrases as 8 kHz G.711 mu-law clips.

These are pre-recorded sentences played on touch, alarm and errors. They are NOT offline speech recognition.

Usage (from the project folder, with the backend's Python environment which already has edge-tts + miniaudio):
    python tools/make_offline_voices.py                      # synthesize with edge-tts (needs internet once)
    python tools/make_offline_voices.py --voice en-GB-SoniaNeural
    python tools/make_offline_voices.py --wav-dir my_voices  # use your own recordings: hello.wav, morning.wav, ...
Without phrases_audio.h the firmware still works and plays chirps instead.
Each clip costs ~8 KB per second of flash; the default 13 phrases are roughly 150-200 KB.
"""
from __future__ import annotations

import argparse
import asyncio
import sys
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "firmware" / "CompanionRobot" / "phrases_audio.h"

# Order MUST match enum sounds::Phrase in sounds.h, and the wording should match TEXT[] in sounds.cpp.
# {name} is replaced by --name (default Aubree; keep it equal to OWNER_NAME in config.h).
PHRASES = [
    ("hello", "Hello! Nice to see you."),
    ("morning", "Wow, you're actually up. Morning, {name}."),
    ("love", "I love you too!"),
    ("tickle", "That tickles!"),
    ("dreams", "Sweet dreams!"),
    ("cold", "It's getting cold in here."),
    ("wake_up", "{name}! {name}! Time to wake up!"),
    ("snooze", "Fine. I'll be back. I'm counting, {name}."),
    ("no_connect", "I can't connect right now."),
    ("name_call", "{name}! {name}! {name}!"),
    ("wake_up_2", "{name}, your bed is not your boyfriend. Get up."),
    ("wake_up_3", "Last chance, {name}. Get up, or it'll be dark again!"),
    ("no_snooze", "Nope. No more snoozes. Get up, {name}!"),
    ("heat_ask", "{name}, it's freezing. Double-tap me and I'll turn the heater on."),
    ("heat_pressed", "Button pressed. Now let's see if the heater agrees."),
    ("heat_ok", "Room's warming up. The heater works. You're welcome."),
    ("heat_fail", "It's not getting warmer. I think the heater is off. Go check, {name}."),
    ("heat_ended", "The heater just gave up. Two hours, as usual."),
    ("too_hot", "It's a sauna in here. Open a window."),
    ("too_dry", "The air is so dry. Drink some water, {name}."),
    ("too_damp", "It's damp in here. Open a window for ten minutes."),
    ("lonely", "Oh, so you do remember me."),
    ("pet_more", "Okay, fine. You can keep doing that."),
]
RATE = 8000
MAX_SECONDS = 7.0  # Ana (child voice) is slower; longest line ~5.6 s. 23 clips stay well under 1 MB


def ulaw_encode(x: np.ndarray) -> np.ndarray:
    """Standard G.711 mu-law (same table the firmware's ulawDecode inverts)."""
    BIAS, CLIP = 0x84, 32635
    s = x.astype(np.int32)
    sign = np.where(s < 0, 0x80, 0)
    mag = np.minimum(np.abs(s), CLIP) + BIAS
    exp = np.zeros_like(mag)
    for e in range(7, 0, -1):
        exp = np.where((exp == 0) & (mag >= (1 << (e + 7))), e, exp)
    mant = (mag >> (exp + 3)) & 0x0F
    return (~(sign | (exp << 4) | mant) & 0xFF).astype(np.uint8)


def ulaw_decode(u: np.ndarray) -> np.ndarray:
    u = ~u.astype(np.int32) & 0xFF
    t = ((u & 0x0F) << 3) + 0x84
    t <<= (u & 0x70) >> 4
    return np.where(u & 0x80, 0x84 - t, t - 0x84).astype(np.int16)


def resample(x: np.ndarray, src: int, dst: int) -> np.ndarray:
    if src == dst or len(x) == 0:
        return x.astype(np.float64)
    if src > dst:  # simple low-pass before decimation (moving average ~ cutoff)
        k = max(1, int(round(src / dst)))
        x = np.convolve(x.astype(np.float64), np.ones(k) / k, mode="same")
    n = int(len(x) * dst / src)
    return np.interp(np.linspace(0, len(x) - 1, n), np.arange(len(x)), x)


def prepare(pcm: np.ndarray, rate: int) -> np.ndarray:
    y = resample(pcm.astype(np.float64), rate, RATE)
    thr = 0.02 * (np.abs(y).max() or 1)
    idx = np.flatnonzero(np.abs(y) > thr)
    if len(idx):
        y = y[max(0, idx[0] - 160): idx[-1] + 400]     # trim silence, keep 20 ms lead / 50 ms tail
    y = y[: int(MAX_SECONDS * RATE)]
    peak = np.abs(y).max() or 1
    y = y * (0.85 * 32767 / peak)                        # normalise; firmware volume still applies
    fade = min(80, len(y) // 4)
    if fade:
        y[:fade] *= np.linspace(0, 1, fade)
        y[-fade:] *= np.linspace(1, 0, fade)
    return np.clip(y, -32768, 32767).astype(np.int16)


def read_wav(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path)) as w:
        if w.getsampwidth() != 2:
            raise SystemExit(f"{path}: only 16-bit PCM WAV is supported")
        a = np.frombuffer(w.readframes(w.getnframes()), "<i2")
        if w.getnchannels() > 1:
            a = a.reshape(-1, w.getnchannels()).mean(axis=1)
        return a, w.getframerate()


async def edge_mp3(text: str, voice: str, rate: str = "+8%", pitch: str = "+0Hz") -> bytes:
    import edge_tts
    mp3 = b""
    async for chunk in edge_tts.Communicate(text, voice, rate=rate, pitch=pitch).stream():
        if chunk["type"] == "audio":
            mp3 += chunk["data"]
    return mp3


async def edge_clip(text: str, voice: str, rate: str = "+8%", pitch: str = "+0Hz") -> tuple[np.ndarray, int]:
    import edge_tts
    import miniaudio
    mp3 = b""
    async for chunk in edge_tts.Communicate(text, voice, rate=rate, pitch=pitch).stream():
        if chunk["type"] == "audio":
            mp3 += chunk["data"]
    d = miniaudio.decode(mp3, output_format=miniaudio.SampleFormat.SIGNED16, nchannels=1, sample_rate=24000)
    return np.frombuffer(d.samples, dtype=np.int16), 24000


def write_header(clips: list[np.ndarray], source: str) -> int:
    lines = ["// Generated by tools/make_offline_voices.py - do not edit by hand.",
             f"// Source: {source}. 8 kHz G.711 mu-law. Delete this file to fall back to chirps.",
             "#pragma once", "#include <Arduino.h>", "#define PHRASES_AUDIO_AVAILABLE 1",
             "struct PhraseClip { const uint8_t* data; uint32_t len; };", ""]
    total = 0
    for (name, text), pcm in zip(PHRASES, clips):
        u = ulaw_encode(pcm)
        total += len(u)
        lines.append(f"// \"{text}\" ({len(u) / RATE:.2f} s)")
        lines.append(f"static const uint8_t CLIP_{name.upper()}[] PROGMEM = {{")
        for i in range(0, len(u), 24):
            lines.append("  " + ",".join(str(int(b)) for b in u[i:i + 24]) + ",")
        lines.append("};")
    lines.append("static const PhraseClip PHRASE_CLIPS[] = {")
    for name, _ in PHRASES:
        lines.append(f"  {{CLIP_{name.upper()}, sizeof(CLIP_{name.upper()})}},")
    lines.append("};")
    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return total


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--voice", default="en-US-AnaNeural", help="edge-tts voice (default en-US-AnaNeural, chosen 2026-12-11)")
    ap.add_argument("--pitch", default="+0Hz", help='voice pitch shift, e.g. "+20Hz" for a cuter, higher voice')
    ap.add_argument("--rate", default="+8%", help='speaking speed, e.g. "+8%%"')
    ap.add_argument("--preview", action="store_true",
                    help="only write voice_preview/*.mp3 + *_robot.wav samples to compare voices; firmware untouched")
    ap.add_argument("--name", default="Aubree", help="name the alarm shouts (same as OWNER_NAME in config.h)")
    ap.add_argument("--wav-dir", type=Path, help="folder with hello.wav, morning.wav, ... (16-bit PCM)")
    a = ap.parse_args()
    if a.preview:
        preview(a.name)
        return
    global PHRASES
    PHRASES = [(n, t.format(name=a.name)) for n, t in PHRASES]
    clips = []
    for name, text in PHRASES:
        if a.wav_dir:
            p = a.wav_dir / f"{name}.wav"
            if not p.exists():
                sys.exit(f"missing {p}")
            pcm, rate = read_wav(p)
        else:
            try:
                pcm, rate = asyncio.run(edge_clip(text, a.voice, a.rate, a.pitch))
            except Exception as e:  # noqa: BLE001
                sys.exit(f"edge-tts failed for {name!r}: {type(e).__name__}: {e}\n"
                         "Check the internet connection, or record WAVs and use --wav-dir.")
        clip = prepare(pcm, rate)
        clips.append(clip)
        print(f"  {name:<11} {len(clip) / RATE:4.2f} s  \"{text}\"")
    total = write_header(clips, a.wav_dir.name if a.wav_dir else f"edge-tts {a.voice} pitch {a.pitch} rate {a.rate}")
    print(f"wrote {OUT} ({total / 1024:.1f} KB of audio). Re-compile the firmware to include it.")


PREVIEW_CANDIDATES = [
    # (file label, voice, pitch)
    ("1_maisie_uk_child", "en-GB-MaisieNeural", "+0Hz"),
    ("2_maisie_uk_child_higher", "en-GB-MaisieNeural", "+25Hz"),
    ("3_ana_us_child", "en-US-AnaNeural", "+0Hz"),
    ("4_ana_us_child_higher", "en-US-AnaNeural", "+25Hz"),
    ("5_sonia_uk_higher", "en-GB-SoniaNeural", "+40Hz"),
    ("6_sonia_uk_current", "en-GB-SoniaNeural", "+0Hz"),
]


def preview(name: str) -> None:
    """Write each candidate voice twice: the clean mp3, and *_robot.wav = exactly how the robot will sound (8 kHz)."""
    out = ROOT / "voice_preview"
    out.mkdir(exist_ok=True)
    text = f"{name}! {name}! Time to wake up! Your bed is not your boyfriend."
    import miniaudio
    for label, voice, pitch in PREVIEW_CANDIDATES:
        try:
            mp3 = asyncio.run(edge_mp3(text, voice, "+8%", pitch))
        except Exception as e:  # noqa: BLE001
            print(f"  {label}: failed ({type(e).__name__}: {e})")
            continue
        (out / f"{label}.mp3").write_bytes(mp3)
        d = miniaudio.decode(mp3, output_format=miniaudio.SampleFormat.SIGNED16, nchannels=1, sample_rate=24000)
        clip = prepare(np.frombuffer(d.samples, dtype=np.int16), 24000)
        with wave.open(str(out / f"{label}_robot.wav"), "wb") as w:
            w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE)
            w.writeframes(np.asarray(clip, dtype="<i2").tobytes())
        print(f"  {label:<26} {voice} pitch {pitch}")
    print(f"open {out} and listen. Then run e.g.:\n"
          f'  python tools\\make_offline_voices.py --voice en-GB-MaisieNeural --pitch "+25Hz"')


if __name__ == "__main__":
    main()
