"""Offline mode check: Edge TTS makes a spoken test phrase -> local Whisper -> fixed-dialog reply.
Needs internet only for Edge TTS and for the one-time model download. Prints no secrets."""
from __future__ import annotations

import asyncio
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from app import audio  # noqa: E402
from app.asr import LocalASR  # noqa: E402
from app.config import load_settings  # noqa: E402
from app.rules import Dialog  # noqa: E402
from app.tts import EdgeTTS  # noqa: E402

PHRASES = ["你好，你叫什么名字？", "Hello, can you hear me?", "现在几点了"]


async def main() -> int:
    cfg = load_settings({"ASR_PROVIDER": "local", "LLM_PROVIDER": "rules", "ROBOT_NAME": "Companion",
                         "ASR_LOCAL_MODEL": sys.argv[1] if len(sys.argv) > 1 else "base"})
    asr = LocalASR(cfg)
    t0 = time.time()
    asr.warmup()
    print(f"[model] {cfg.asr_local_model} loaded in {time.time() - t0:.1f}s")
    dlg = Dialog(Path(__file__).resolve().parent.parent / "dialog.json", cfg.robot_name)
    tts = EdgeTTS(cfg)
    bad = 0
    for ph in PHRASES:
        wav = audio.pcm_to_wav(await tts.synth(ph))
        t0 = time.time()
        heard = await asr.transcribe(wav)
        dt = time.time() - t0
        print(f"[asr ] {dt:4.1f}s  said={ph!r}  heard={heard!r}")
        print(f"[rule] -> {dlg.reply(heard)}")
        bad += not heard.strip()
    print("OFFLINE OK" if not bad else "OFFLINE PROBLEM: empty transcript")
    return 1 if bad else 0


raise SystemExit(asyncio.run(main()))
