"""Speech recognition providers."""
from __future__ import annotations

import asyncio
import logging
import threading

import httpx

from .audio import parse_wav, pcm_to_array, rms
from .config import Settings
from .errors import UpstreamError, retry_async
from .text import looks_like_hallucination

log = logging.getLogger("voice.asr")


class OpenAICompatASR:
    """POST {base}/audio/transcriptions (multipart). Works with OpenAI, Groq, SiliconFlow, etc."""

    def __init__(self, cfg: Settings, client: httpx.AsyncClient):
        self.cfg = cfg
        self.client = client

    async def transcribe(self, wav: bytes) -> str:
        cfg = self.cfg
        if not cfg.asr_api_key:
            raise UpstreamError("asr", "ASR_API_KEY is not configured on the backend", 503)

        async def call() -> str:
            data = {"model": cfg.asr_model, "response_format": "json"}
            if cfg.asr_language:
                data["language"] = cfg.asr_language
            if cfg.asr_prompt:
                data["prompt"] = cfg.asr_prompt
            r = await self.client.post(
                f"{cfg.asr_base_url}/audio/transcriptions",
                headers={"Authorization": f"Bearer {cfg.asr_api_key}"},
                data=data,
                files={"file": ("speech.wav", wav, "audio/wav")},
                timeout=cfg.asr_timeout_s,
            )
            if r.status_code != 200:
                raise UpstreamError.from_response("asr", r)
            try:
                return (r.json().get("text") or "").strip()
            except ValueError:
                raise UpstreamError("asr", "invalid JSON from ASR endpoint", 502)

        return await retry_async("asr", call)


class MockASR:
    """Offline stand-in: fixed text, but only if the audio actually contains sound."""

    def __init__(self, cfg: Settings, text: str = "你好，今天天气怎么样？"):
        self.cfg = cfg
        self.text = text

    async def transcribe(self, wav: bytes) -> str:
        from .audio import parse_wav

        pcm, _ = parse_wav(wav)
        return self.text if rms(pcm_to_array(pcm)) > 200 else ""


ZH_PROMPT = "以下是普通话的句子，使用简体中文。"


class LocalASR:
    """Fully offline recognition with faster-whisper (CPU, int8). First start downloads the model once."""

    def __init__(self, cfg: Settings):
        self.cfg = cfg
        self._model = None
        self._lock = threading.Lock()

    def warmup(self) -> None:
        with self._lock:
            if self._model is None:
                from faster_whisper import WhisperModel
                log.info("loading local ASR model %r (first run downloads it) ...", self.cfg.asr_local_model)
                self._model = WhisperModel(self.cfg.asr_local_model, device="cpu", compute_type="int8")
                log.info("local ASR model ready")

    def _run(self, wav: bytes) -> str:
        import numpy as np

        self.warmup()
        pcm, _ = parse_wav(wav)
        x = np.frombuffer(pcm, dtype="<i2").astype(np.float32) / 32768.0
        lang = self.cfg.asr_language or None
        prompt = self.cfg.asr_prompt or None
        kw = dict(beam_size=1, vad_filter=False, condition_on_previous_text=False, temperature=0.0)
        with self._lock:
            if lang is None:
                # cheap language pick restricted to Chinese/English (noise often fools the full detector)
                try:
                    _, _, probs = self._model.detect_language(x)
                    p = dict(probs)
                    lang = "zh" if p.get("zh", 0) >= p.get("en", 0) else "en"
                except Exception:
                    lang = None
            if lang == "zh" and prompt is None:
                prompt = ZH_PROMPT           # biases Whisper to Simplified Chinese
            segs, info = self._model.transcribe(x, language=lang, initial_prompt=prompt, **kw)
            text = "".join(s.text for s in segs).strip()
        if prompt == ZH_PROMPT and looks_like_hallucination(text, ZH_PROMPT):
            return ""                         # Whisper echoed the prompt on a silent/noisy clip
        return text

    async def transcribe(self, wav: bytes) -> str:
        try:
            return await asyncio.to_thread(self._run, wav)
        except ImportError:
            raise UpstreamError("asr", "faster-whisper is not installed (run tools\\06_offline_setup.bat)", 503)
        except UpstreamError:
            raise
        except Exception as e:
            raise UpstreamError("asr", f"local ASR failed: {type(e).__name__}: {str(e)[:150]}", 502)


def make_asr(cfg: Settings, client: httpx.AsyncClient):
    if cfg.asr_provider == "mock":
        return MockASR(cfg)
    if cfg.asr_provider == "local":
        return LocalASR(cfg)
    return OpenAICompatASR(cfg, client)
