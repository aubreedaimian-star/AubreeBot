"""Minimal real-API check: Edge TTS -> ASR -> LLM, one request each, no retries.

Prints status only; never prints keys or raw provider messages for auth errors.
Stops at the first 401/429/quota problem.  Run from backend/:  python scripts/check_apis.py
"""
from __future__ import annotations

import asyncio
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import httpx  # noqa: E402

from app import audio  # noqa: E402
from app.config import load_settings  # noqa: E402
from app.tts import EdgeTTS  # noqa: E402


def err_summary(r: httpx.Response) -> str:
    try:
        e = r.json().get("error", {})
        return f"HTTP {r.status_code} type={e.get('type')} code={e.get('code')}"
    except Exception:
        return f"HTTP {r.status_code}"


def fatal(stage: str, r: httpx.Response) -> None:
    code = r.status_code
    if code == 401:
        why = "API key rejected (401). Check the key in backend/.env."
    elif code == 429:
        why = "429: rate limit or insufficient balance/quota. Check platform.openai.com billing. NOT retrying."
    elif code == 403:
        why = "403: key/project has no access to this model or region."
    else:
        return
    print(f"[{stage}] FAIL {err_summary(r)} -> {why}")
    sys.exit(2)


async def main() -> int:
    cfg = load_settings()
    ok = {}
    async with httpx.AsyncClient(timeout=40) as client:
        # 1. TTS (free, no key)
        try:
            pcm = await EdgeTTS(cfg).synth("Hello, I am Companion. Nice to meet you.")
            print(f"[tts ] OK edge voice, {audio.duration_ms(pcm)} ms of 16 kHz PCM")
            ok["tts"] = True
        except Exception as e:
            print(f"[tts ] FAIL {type(e).__name__}: {str(e)[:150]}")
            return 1
        wav = audio.pcm_to_wav(pcm)

        # 2. ASR: preferred model first, whisper-1 fallback only on a model-level 400/404
        models = [cfg.asr_model] + (["whisper-1"] if cfg.asr_model != "whisper-1" else [])
        for m in models:
            r = await client.post(f"{cfg.asr_base_url}/audio/transcriptions",
                                  headers={"Authorization": f"Bearer {cfg.asr_api_key}"},
                                  data={"model": m, "response_format": "json"},
                                  files={"file": ("speech.wav", wav, "audio/wav")})
            fatal("asr ", r)
            if r.status_code == 200:
                text = (r.json().get("text") or "").strip()
                print(f"[asr ] OK model={m} heard: {text}")
                ok["asr"] = m
                break
            print(f"[asr ] model={m} {err_summary(r)}")
        else:
            print("[asr ] FAIL no ASR model worked")
            return 1

        # 3. LLM: one tiny completion
        r = await client.post(f"{cfg.llm_base_url}/chat/completions",
                              headers={"Authorization": f"Bearer {cfg.llm_api_key}"},
                              json={"model": cfg.llm_model, "max_tokens": 40,
                                    "messages": [{"role": "user", "content": "用一句话向我问好。"}]})
        fatal("llm ", r)
        if r.status_code != 200:
            print(f"[llm ] FAIL {err_summary(r)}")
            return 1
        print(f"[llm ] OK model={cfg.llm_model} reply: {r.json()['choices'][0]['message']['content'].strip()}")
    print("ALL OK. ASR model that works:", ok["asr"])
    return 0


raise SystemExit(asyncio.run(main()))
