"""Text-to-speech providers. Every provider returns 16 kHz mono s16le PCM for ONE sentence."""
from __future__ import annotations

import asyncio
import logging

import httpx
import numpy as np

from . import audio
from .config import Settings
from .errors import UpstreamError, retry_async
from .text import is_chinese

log = logging.getLogger("voice.tts")


class OpenAICompatTTS:
    """POST {base}/audio/speech. pcm = raw s16le mono (OpenAI: 24 kHz), wav, or mp3."""

    def __init__(self, cfg: Settings, client: httpx.AsyncClient):
        self.cfg = cfg
        self.client = client

    async def synth(self, text: str) -> bytes:
        cfg = self.cfg
        if not cfg.tts_api_key:
            raise UpstreamError("tts", "TTS_API_KEY is not configured on the backend", 503)

        async def call() -> bytes:
            r = await self.client.post(
                f"{cfg.tts_base_url}/audio/speech",
                headers={"Authorization": f"Bearer {cfg.tts_api_key}"},
                json={"model": cfg.tts_model, "voice": cfg.tts_voice, "input": text,
                      "response_format": cfg.tts_response_format},
                timeout=cfg.tts_timeout_s,
            )
            if r.status_code != 200:
                raise UpstreamError.from_response("tts", r)
            return r.content

        body = await retry_async("tts", call)
        try:
            fmt = cfg.tts_response_format
            if fmt == "pcm":
                x, rate = audio.pcm_to_array(body), cfg.tts_pcm_sample_rate
            elif fmt == "wav":
                pcm, rate = audio.parse_wav(body)
                x = audio.pcm_to_array(pcm)
            elif fmt == "mp3":
                x, rate = await asyncio.to_thread(audio.decode_mp3, body)
            else:
                raise UpstreamError("tts", f"unsupported TTS_RESPONSE_FORMAT {fmt}", 500)
        except UpstreamError:
            raise
        except Exception as e:  # corrupt audio from the provider
            raise UpstreamError("tts", f"cannot decode TTS audio: {type(e).__name__}", 502)
        return audio.to_device_pcm(x, rate)


class EdgeTTS:
    """Microsoft Edge neural voices (edge-tts). Free, MP3 output, chooses voice by language."""

    def __init__(self, cfg: Settings):
        self.cfg = cfg

    async def synth(self, text: str) -> bytes:
        import edge_tts

        cfg = self.cfg
        voice = cfg.edge_voice_zh if is_chinese(text) else cfg.edge_voice_en

        async def call() -> bytes:
            comm = edge_tts.Communicate(text, voice, rate=cfg.edge_rate, pitch=cfg.edge_pitch)
            chunks = bytearray()

            async def collect() -> None:
                async for c in comm.stream():
                    if c["type"] == "audio":
                        chunks.extend(c["data"])

            await asyncio.wait_for(collect(), cfg.tts_timeout_s)
            if not chunks:
                raise UpstreamError("tts", "edge-tts returned no audio", 502, transient=True)
            return bytes(chunks)

        try:
            mp3 = await retry_async("tts", call)
        except UpstreamError:
            raise
        except Exception as e:
            # edge-tts raises aiohttp / websocket / NoAudioReceived errors
            raise UpstreamError("tts", f"edge-tts failed: {type(e).__name__}: {str(e)[:120]}", 502)
        try:
            x, rate = await asyncio.to_thread(audio.decode_mp3, mp3)
        except Exception as e:
            raise UpstreamError("tts", f"cannot decode edge-tts MP3: {type(e).__name__}", 502)
        return audio.to_device_pcm(x, rate)


class MockTTS:
    """Offline stand-in: a short two-tone chirp whose length follows the text length."""

    def __init__(self, cfg: Settings):
        self.cfg = cfg

    async def synth(self, text: str) -> bytes:
        ms = min(2500, 250 + 60 * len(text))
        a = audio.tone_pcm(523, ms // 2, 0.25)
        b = audio.tone_pcm(659, ms - ms // 2, 0.25)
        x = audio.pcm_to_array(a + b)
        return audio.to_device_pcm(x, 16000)


def make_tts(cfg: Settings, client: httpx.AsyncClient):
    if cfg.tts_provider == "mock":
        return MockTTS(cfg)
    if cfg.tts_provider == "openai":
        return OpenAICompatTTS(cfg, client)
    return EdgeTTS(cfg)
