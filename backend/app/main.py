"""FastAPI entry point.  Run:  python -m uvicorn app.main:app --host 0.0.0.0 --port 8000"""
from __future__ import annotations

import asyncio
import hmac
import logging
import time
from contextlib import asynccontextmanager
from datetime import datetime
from pathlib import Path
from typing import Optional
from urllib.parse import quote

import httpx
from fastapi import FastAPI, HTTPException, Request
from fastapi.responses import JSONResponse, Response, StreamingResponse

from . import __version__, audio
from .config import TARGET_RATE, Settings, load_settings
from .discovery import start_discovery
from .errors import UpstreamError
from .pipeline import Pipeline
from .session import SessionStore
from . import robot_bridge
from .tools import registry as tool_registry

log = logging.getLogger("voice.main")
PCM_CHUNK = 4096


def create_app(settings: Optional[Settings] = None, pipeline: Optional[Pipeline] = None) -> FastAPI:
    cfg = settings or load_settings()
    logging.basicConfig(level=getattr(logging, cfg.log_level, logging.INFO),
                        format="%(asctime)s %(levelname)-7s %(name)s: %(message)s", datefmt="%H:%M:%S")
    try:   # also keep a plain-text log next to the project (never contains API keys)
        from pathlib import Path
        from logging.handlers import RotatingFileHandler
        logdir = Path(__file__).resolve().parent.parent.parent / "logs"
        logdir.mkdir(exist_ok=True)
        fh = RotatingFileHandler(logdir / "backend.log", maxBytes=1_000_000, backupCount=2, encoding="utf-8")
        fh.setFormatter(logging.Formatter("%(asctime)s %(levelname)-7s %(name)s: %(message)s", "%H:%M:%S"))
        logging.getLogger().addHandler(fh)
    except Exception:
        pass
    # never let httpx log full request URLs with credentials in them at INFO
    logging.getLogger("httpx").setLevel(logging.WARNING)

    @asynccontextmanager
    async def lifespan(app: FastAPI):
        client = httpx.AsyncClient(timeout=httpx.Timeout(30.0, connect=10.0))
        app.state.client = client
        app.state.pipeline = pipeline or Pipeline(cfg, client)
        app.state.robot = robot_bridge.install(tool_registry, cfg, client)
        if app.state.robot is not None and hasattr(app.state.pipeline, "context_provider"):
            app.state.pipeline.context_provider = robot_bridge.ContextCache(app.state.robot, cfg.robot_context_ttl_s)
        warm = getattr(getattr(app.state.pipeline, "asr", None), "warmup", None)
        if callable(warm):      # offline ASR: load the model now so the first turn is not slow
            asyncio.create_task(asyncio.to_thread(warm))
        app.state.sessions = SessionStore(cfg.session_idle_minutes, cfg.history_max_messages)
        app.state.turn_no = 0
        transport = None
        if cfg.discovery_enabled:
            transport = await start_discovery(cfg.discovery_port, cfg.port)
        for p in cfg.problems():
            log.warning("CONFIG: %s", p)
        log.info("voice backend %s ready: asr=%s llm=%s(%s) tts=%s", __version__, cfg.asr_provider,
                 cfg.llm_provider, cfg.llm_model, cfg.tts_provider)
        try:
            yield
        finally:
            if transport:
                transport.close()
            if app.state.robot is not None:
                tool_registry.unregister_all()
            await client.aclose()

    app = FastAPI(title="ESP32 Voice Companion backend", version=__version__, lifespan=lifespan)
    app.state.cfg = cfg

    # ------------------------------------------------------------------ helpers
    async def drain(request: Request) -> None:
        """Consume (a bounded amount of) an upload so the client sees our error instead of a reset connection."""
        total = 0
        try:
            it = request.stream().__aiter__()
            while total < 2_000_000:
                chunk = await asyncio.wait_for(it.__anext__(), timeout=3.0)
                total += len(chunk)
        except (StopAsyncIteration, asyncio.TimeoutError, Exception):
            pass

    def check_token(request: Request) -> None:
        if cfg.device_token:
            got = request.headers.get("x-device-token", "")
            if not hmac.compare_digest(got.encode(), cfg.device_token.encode()):
                raise HTTPException(401, "bad or missing X-Device-Token")

    def device_id(request: Request) -> str:
        return request.headers.get("x-device-id", "default")[:64]

    def err(status: int, stage: str, detail: str) -> JSONResponse:
        return JSONResponse({"error": detail, "stage": stage}, status_code=status,
                            headers={"Cache-Control": "no-store"})

    async def read_audio(request: Request) -> bytes:
        """Reads the (chunked) upload with a size cap and an idle timeout. Returns mono s16le 16 kHz PCM."""
        max_bytes = cfg.max_upload_seconds * TARGET_RATE * 2 + 4096
        buf = bytearray()
        it = request.stream().__aiter__()
        while True:
            try:
                chunk = await asyncio.wait_for(it.__anext__(), timeout=10.0)
            except StopAsyncIteration:
                break
            except asyncio.TimeoutError:
                raise HTTPException(408, "upload stalled")
            buf += chunk
            if len(buf) > max_bytes:
                raise HTTPException(413, f"audio longer than {cfg.max_upload_seconds}s")
        data = bytes(buf)
        ctype = request.headers.get("content-type", "")
        if data[:4] == b"RIFF" or "wav" in ctype:
            try:
                pcm, rate = audio.parse_wav(data)
            except Exception:
                raise HTTPException(400, "invalid WAV upload")
            if rate != TARGET_RATE:
                pcm = audio.array_to_pcm(audio.resample(audio.pcm_to_array(pcm), rate, TARGET_RATE))
            return pcm
        rate_hdr = request.headers.get("x-sample-rate")
        if rate_hdr and rate_hdr.strip() != str(TARGET_RATE):
            raise HTTPException(400, f"X-Sample-Rate must be {TARGET_RATE} for raw PCM")
        return data[: len(data) // 2 * 2]

    def save_debug(pcm: bytes, n: int) -> None:
        d = Path(cfg.debug_audio_dir)
        d.mkdir(parents=True, exist_ok=True)
        (d / f"{datetime.now():%Y%m%d_%H%M%S}_turn{n}.wav").write_bytes(audio.pcm_to_wav(pcm))
        files = sorted(d.glob("*.wav"))
        for old in files[: max(0, len(files) - cfg.debug_audio_keep)]:
            old.unlink(missing_ok=True)

    def pcm_response(first: bytes, rest, headers: dict, on_done=None) -> StreamingResponse:
        async def body():
            try:
                for i in range(0, len(first), PCM_CHUNK):
                    yield first[i:i + PCM_CHUNK]
                async for pcm in rest:
                    for i in range(0, len(pcm), PCM_CHUNK):
                        yield pcm[i:i + PCM_CHUNK]
            except Exception as e:
                log.error("reply stream aborted: %s", e)
                raise
            finally:
                await rest.aclose()
                if on_done:
                    on_done()
        h = {"X-Sample-Rate": str(TARGET_RATE), "X-Audio-Format": "pcm_s16le;channels=1", "Cache-Control": "no-store", **headers}
        return StreamingResponse(body(), media_type="application/octet-stream", headers=h)

    # ------------------------------------------------------------------ endpoints
    @app.get("/health")
    async def health():
        return {
            "status": "ok", "version": __version__,
            "providers": {"asr": cfg.asr_provider, "llm": cfg.llm_provider, "tts": cfg.tts_provider},
            "keys_configured": cfg.key_status(),
            "problems": cfg.problems(),
            "tools": tool_registry.status(),
            "sessions": len(app.state.sessions),
        }

    @app.post("/api/v1/voice/chat")
    async def voice_chat(request: Request):
        robot_bridge.note_robot_host(request.client.host if request.client else None)
        try:
            check_token(request)
        except HTTPException:
            await drain(request)
            raise
        t0 = time.monotonic()
        pl: Pipeline = app.state.pipeline
        app.state.turn_no += 1
        n = app.state.turn_no
        did = device_id(request)

        pcm = await read_audio(request)
        dur = audio.duration_ms(pcm)
        level = audio.rms(audio.pcm_to_array(pcm))
        log.info("turn %d from %s: %d ms audio, rms=%.0f (%.1f dBFS)", n, did, dur, level, audio.dbfs(level))
        if cfg.debug_save_audio and pcm:
            await asyncio.to_thread(save_debug, pcm, n)
        if dur < cfg.min_audio_ms:
            return Response(status_code=204, headers={"X-Transcript": ""})

        session = app.state.sessions.get(did)
        if not await session.begin(n):
            return err(409, "session", "previous turn still running")

        def release():
            session.end(n)

        try:
            budget_end = t0 + cfg.turn_timeout_s

            async def first_audio():
                text = await pl.transcribe(pcm)
                t_asr = time.monotonic() - t0
                if not text:
                    return text, None, None, t_asr
                log.info("turn %d ASR (%.1fs): %s", n, t_asr, text)
                rest = pl.speak(pl.reply_sentences(session, text))
                try:
                    first = await rest.__anext__()
                except StopAsyncIteration:
                    await rest.aclose()
                    raise UpstreamError("llm", "model produced no speakable reply", 502)
                except BaseException:
                    await rest.aclose()
                    raise
                return text, first, rest, t_asr

            try:
                text, first, rest, t_asr = await asyncio.wait_for(first_audio(), timeout=max(1.0, budget_end - time.monotonic()))
            except asyncio.TimeoutError:
                release()
                log.error("turn %d timed out waiting for first audio", n)
                return err(504, "timeout", "reply took too long")
            except UpstreamError as e:
                release()
                log.error("turn %d failed at %s: %s", n, e.stage, e.detail)
                return err(e.status, e.stage, e.detail)

            if not text:
                release()
                log.info("turn %d: no usable speech in audio", n)
                return Response(status_code=204, headers={"X-Transcript": ""})

            log.info("turn %d first audio ready after %.1fs", n, time.monotonic() - t0)
            return pcm_response(first, rest, {"X-Transcript": quote(text[:150])},
                                on_done=lambda: (release(), log.info("turn %d finished in %.1fs", n, time.monotonic() - t0)))
        except BaseException:
            release()
            raise

    @app.get("/api/v1/debug/say")
    async def debug_say(request: Request, text: str = "你好，我是你的AI小伙伴。"):
        """Speak a fixed text without microphone/ASR/LLM: tests TTS + network + speaker."""
        check_token(request)
        pl: Pipeline = app.state.pipeline
        gen = pl.say(text[:300])
        try:
            first = await asyncio.wait_for(gen.__anext__(), timeout=cfg.turn_timeout_s)
        except StopAsyncIteration:
            return Response(status_code=204)
        except asyncio.TimeoutError:
            await gen.aclose()
            return err(504, "timeout", "TTS took too long")
        except UpstreamError as e:
            await gen.aclose()
            return err(e.status, e.stage, e.detail)
        return pcm_response(first, gen, {})

    @app.post("/api/v1/debug/chat-text")
    async def debug_chat_text(request: Request):
        """Text in, text out (no audio): quick check of LLM + memory + tools. Body: {"text": "..."}"""
        check_token(request)
        body = await request.json()
        text = str(body.get("text", "")).strip()
        if not text:
            raise HTTPException(400, "text required")
        pl: Pipeline = app.state.pipeline
        session = app.state.sessions.get("debug-text")
        app.state.turn_no += 1
        n = app.state.turn_no
        if not await session.begin(n):
            return err(409, "session", "previous turn still running")
        try:
            parts = [s async for s in pl.reply_sentences(session, text)]
        except UpstreamError as e:
            return err(e.status, e.stage, e.detail)
        finally:
            session.end(n)
        return {"reply": " ".join(parts)}

    @app.post("/api/v1/session/reset")
    async def reset(request: Request):
        check_token(request)
        return {"reset": app.state.sessions.reset(device_id(request))}

    @app.get("/api/v1/tools")
    async def tools(request: Request):
        check_token(request)
        return {"tools": tool_registry.status()}

    return app


def _lazy_app() -> FastAPI:
    return create_app()


app = _lazy_app()
