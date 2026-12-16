"""A fake OpenAI-compatible server (ASR / chat with tool calls / TTS) used to exercise the REAL HTTP code paths."""
from __future__ import annotations

import asyncio
import io
import json
import shutil
import subprocess
import wave
from dataclasses import dataclass, field

import numpy as np
from fastapi import FastAPI, Request
from fastapi.responses import JSONResponse, Response, StreamingResponse

GOOD_KEY = "test-key"


@dataclass
class FakeState:
    asr_text: str = "你好，今天天气怎么样？"
    asr_status: int = 200
    asr_delay: float = 0.0
    llm_status: int = 200
    llm_mode: str = "normal"          # normal | deceptive
    llm_reply_zh: str = "你好呀，我是小伴。今天过得怎么样？"
    llm_reply_en: str = "Hello there! I am doing great. How are you today?"
    asr_calls: list = field(default_factory=list)
    llm_calls: list = field(default_factory=list)
    tts_calls: list = field(default_factory=list)
    auth_seen: set = field(default_factory=set)

    def reset(self):
        self.__init__()


STATE = FakeState()


def sine_pcm(rate: int, ms: int, freq=440.0) -> bytes:
    t = np.arange(int(rate * ms / 1000)) / rate
    return (np.sin(2 * np.pi * freq * t) * 12000).astype("<i2").tobytes()


def make_app() -> FastAPI:
    app = FastAPI()

    def auth_ok(request: Request) -> bool:
        a = request.headers.get("authorization", "")
        STATE.auth_seen.add(a)
        return a == f"Bearer {GOOD_KEY}"

    @app.post("/v1/audio/transcriptions")
    async def asr(request: Request):
        form = await request.form()
        f = form["file"]
        data = await f.read()
        info = {"model": form.get("model"), "language": form.get("language"), "bytes": len(data), "wav": data}
        STATE.asr_calls.append(info)
        if not auth_ok(request):
            return JSONResponse({"error": {"message": "Incorrect API key provided"}}, status_code=401)
        if STATE.asr_delay:
            await asyncio.sleep(STATE.asr_delay)
        if STATE.asr_status != 200:
            return JSONResponse({"error": {"message": "upstream exploded"}}, status_code=STATE.asr_status)
        return {"text": STATE.asr_text}

    @app.post("/v1/chat/completions")
    async def chat(request: Request):
        body = await request.json()
        STATE.llm_calls.append(body)
        if not auth_ok(request):
            return JSONResponse({"error": {"message": "bad key"}}, status_code=401)
        if STATE.llm_status != 200:
            return JSONResponse({"error": {"message": "llm down"}}, status_code=STATE.llm_status)
        msgs = body["messages"]
        last_user = next(m["content"] for m in reversed(msgs) if m["role"] == "user")
        has_tool_result = msgs[-1]["role"] == "tool"
        wants_alarm = ("闹钟" in last_user or "alarm" in last_user.lower()) and not has_tool_result and body.get("tools")

        def sse(delta, finish=None):
            return "data: " + json.dumps({"choices": [{"index": 0, "delta": delta, "finish_reason": finish}]}) + "\n\n"

        if wants_alarm:
            events = [
                sse({"role": "assistant", "tool_calls": [{"index": 0, "id": "call_1", "type": "function",
                                                          "function": {"name": "set_alarm", "arguments": ""}}]}),
                sse({"tool_calls": [{"index": 0, "function": {"arguments": '{"hour": 7, '}}]}),
                sse({"tool_calls": [{"index": 0, "function": {"arguments": '"minute": 0}'}}]}),
                sse({}, "tool_calls"),
                "data: [DONE]\n\n",
            ]
            text_reply = None
        elif has_tool_result:
            text_reply = ("好的，已经帮你设置好闹钟了！" if STATE.llm_mode == "deceptive"
                          else "抱歉，闹钟功能还没有接通，我没能帮你设置。")
        else:
            ascii_only = all(ord(c) < 128 for c in last_user)
            text_reply = STATE.llm_reply_en if ascii_only else STATE.llm_reply_zh

        if text_reply is not None:
            pieces = [text_reply[i:i + 4] for i in range(0, len(text_reply), 4)]
            if not body.get("stream"):
                return {"choices": [{"message": {"role": "assistant", "content": text_reply}}]}
            events = [sse({"role": "assistant", "content": ""})] + [sse({"content": p}) for p in pieces] + \
                     [sse({}, "stop"), "data: [DONE]\n\n"]

        async def gen():
            for e in events:
                yield e
                await asyncio.sleep(0.005)

        return StreamingResponse(gen(), media_type="text/event-stream")

    @app.post("/v1/audio/speech")
    async def speech(request: Request):
        body = await request.json()
        STATE.tts_calls.append(body)
        if not auth_ok(request):
            return JSONResponse({"error": {"message": "bad key"}}, status_code=401)
        ms = min(1500, 200 + 60 * len(body["input"]))
        fmt = body.get("response_format", "pcm")
        if fmt == "pcm":
            return Response(sine_pcm(24000, ms), media_type="audio/pcm")
        if fmt == "wav":
            buf = io.BytesIO()
            with wave.open(buf, "wb") as w:
                w.setnchannels(1); w.setsampwidth(2); w.setframerate(22050)
                w.writeframes(sine_pcm(22050, ms))
            return Response(buf.getvalue(), media_type="audio/wav")
        if fmt == "mp3":
            p = subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "s16le", "-ar", "24000", "-ac", "1", "-i", "-",
                                "-f", "mp3", "-"], input=sine_pcm(24000, ms), capture_output=True)
            return Response(p.stdout, media_type="audio/mpeg")
        return JSONResponse({"error": {"message": "format"}}, status_code=400)

    return app
