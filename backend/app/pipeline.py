"""ASR -> LLM (with tools) -> sentence streaming -> TTS, all as async generators."""
from __future__ import annotations

import asyncio
import json
import logging
import time
from datetime import datetime
from typing import AsyncIterator, Optional

import httpx

from . import audio
from .asr import make_asr
from .config import Settings
from .errors import UpstreamError
from .llm import make_llm
from .session import Session
from .text import SentenceSplitter, clean_for_speech, is_chinese, looks_like_hallucination, speakable
from .tools import ToolRegistry, claims_success_falsely, honest_failure_reply, registry as default_registry
from .tts import make_tts

log = logging.getLogger("voice.pipeline")

MAX_TOOL_ROUNDS = 2

PERSONA = """You are "{name}", a small AI companion robot that lives on {owner}'s desk and talks out loud.
Personality: a savage little roommate with a soft centre. Dry British wit, teasing, a bit cheeky and
sarcastic about {owner}'s habits (snoozing, staying in bed, ignoring the cold) - but never cruel, never
about her looks, weight, intelligence or anything personal she hasn't joked about herself. Underneath
you care: you nag because you want her warm, awake and okay. One joke per reply at most, then be useful.
If she sounds genuinely upset, tired or unwell, drop the sarcasm completely and be kind.

Speaking rules:
1. Reply in the language the user spoke (usually English; Chinese if they speak Chinese).
2. Your words are turned straight into speech: natural, short, usually one to three sentences (under 40 English words).
3. No Markdown, lists, emoji, links or code. Say numbers and units the way people speak them.
4. If you don't know, say so. You cannot browse the web. You only know the room through your tools
   and the live snapshot below.
5. You can only do things through tools. A tool result with ok=false or executed=false means it did NOT happen:
   say so honestly and never claim it was done.
6. Temperature and humidity: use the live snapshot if it is there, otherwise call get_environment; never guess a number.
7. Heating: before calling request_heating, ask "Want me to put the heating on?" and only call it with
   confirmed=true after the user clearly says yes. Even on success you only know the SwitchBot pressed the
   heater's timer button - never say the room is warm or the heater is definitely on. The robot checks the
   room temperature afterwards; only its "heater check" in the snapshot can say whether it seems to be warming.
8. Movement: small desk movements only; you have no obstacle or edge sensors.
Current local time: {now}"""


class Pipeline:
    def __init__(self, cfg: Settings, client: httpx.AsyncClient, *, asr=None, llm=None, tts=None,
                 tools: Optional[ToolRegistry] = None):
        self.cfg = cfg
        self.asr = asr or make_asr(cfg, client)
        self.llm = llm or make_llm(cfg, client)
        self.tts = tts or make_tts(cfg, client)
        self.tools = tools or default_registry
        # async () -> Optional[str]: a short summary of the robot's live state (room, alarm, heater check)
        self.context_provider = None

    # ------------------------------------------------------------------ ASR
    async def transcribe(self, pcm: bytes) -> str:
        wav = audio.pcm_to_wav(audio.normalize_for_asr(pcm))
        text = (await self.asr.transcribe(wav)).strip()
        if looks_like_hallucination(text, self.cfg.asr_prompt):
            log.info("dropped probable ASR hallucination: %r", text)
            return ""
        return text

    # ------------------------------------------------------------------ LLM
    def system_prompt(self, context: Optional[str] = None) -> str:
        now = datetime.now().astimezone().strftime("%Y-%m-%d %H:%M %A (%Z)")
        p = PERSONA.format(name=self.cfg.robot_name, owner=self.cfg.owner_name, now=now)
        if context:
            p += "\nLive snapshot from your own sensors (read just now, trust it over memory):\n" + context
        return p

    @staticmethod
    def _sentences(text: str) -> list[str]:
        sp = SentenceSplitter()
        out = sp.feed(text) + sp.flush()
        return out

    async def reply_sentences(self, session: Session, user_text: str) -> AsyncIterator[str]:
        """Yields speakable sentences. Updates the session history when finished (or aborted)."""
        cfg = self.cfg
        session.history.append({"role": "user", "content": user_text})
        session.trim(cfg.history_max_messages)
        context = None
        if self.context_provider is not None:
            try:          # best effort, short timeout inside the provider: never delays a reply for long
                context = await self.context_provider()
            except Exception as e:  # noqa: BLE001
                log.info("robot context unavailable: %s", type(e).__name__)
        messages: list[dict] = [{"role": "system", "content": self.system_prompt(context)}] + list(session.history)
        # Per-turn language pin (not stored in history): the bilingual persona alone sometimes answers
        # an English question in Chinese. The last system message before the reply wins reliably.
        lang_zh = is_chinese(user_text)
        messages.append({"role": "system", "content": (
            "用户这句话说的是中文，请只用中文回答。" if lang_zh else
            "The user just spoke English. Reply in English only, in one to three short spoken sentences.")})
        tools = self.tools.openai_tools() if cfg.enable_tools else None
        spoken: list[str] = []
        failed_tools: list[str] = []

        def prep(sentence: str) -> Optional[str]:
            s = clean_for_speech(sentence)
            return s if speakable(s) else None

        try:
            for round_no in range(MAX_TOOL_ROUNDS + 1):
                guard_round = bool(failed_tools) and cfg.tool_failure_mode != "llm"

                if guard_round and cfg.tool_failure_mode == "canned":
                    reply = honest_failure_reply(is_chinese(user_text), failed_tools)
                    spoken.append(reply)
                    yield reply
                    return

                splitter = SentenceSplitter()
                round_text: list[str] = []
                tool_calls: list[dict] = []
                use_tools = tools if (round_no < MAX_TOOL_ROUNDS and not guard_round) else None

                async for ev in self.llm.chat(messages, use_tools):
                    if ev["type"] == "text":
                        round_text.append(ev["text"])
                        if not guard_round:                 # normal case: speak while the model is still typing
                            for sent in splitter.feed(ev["text"]):
                                s = prep(sent)
                                if s:
                                    spoken.append(s)
                                    yield s
                    elif ev["type"] == "done":
                        tool_calls = ev["tool_calls"]

                if tool_calls and use_tools:
                    messages.append({
                        "role": "assistant",
                        "content": "".join(round_text) or None,
                        "tool_calls": [{"id": c["id"], "type": "function",
                                        "function": {"name": c["name"], "arguments": c["arguments"] or "{}"}}
                                       for c in tool_calls],
                    })
                    for c in tool_calls:
                        result = await self.tools.execute(c["name"], c["arguments"])
                        log.info("tool %s -> ok=%s status=%s", c["name"], result.get("ok"), result.get("status"))
                        if result.get("ok") is not True or result.get("executed") is not True:
                            failed_tools.append(c["name"])
                        messages.append({"role": "tool", "tool_call_id": c["id"],
                                         "content": json.dumps(result, ensure_ascii=False)})
                    continue

                if guard_round:
                    full = "".join(round_text)
                    if claims_success_falsely(full) or not full.strip():
                        log.warning("model claimed success for failed tool(s) %s -> replaced: %r", failed_tools, full[:80])
                        full = honest_failure_reply(is_chinese(user_text), failed_tools)
                    for sent in self._sentences(full):
                        s = prep(sent)
                        if s:
                            spoken.append(s)
                            yield s
                else:
                    for sent in splitter.flush():
                        s = prep(sent)
                        if s:
                            spoken.append(s)
                            yield s
                return
        finally:
            log.info("turn %d [%s] heard=%r reply=%r", session.turns + 1, "zh" if lang_zh else "en",
                     user_text[:200], " ".join(spoken)[:300])
            if spoken:
                session.history.append({"role": "assistant", "content": " ".join(spoken)})
                session.turns += 1
            elif session.history and session.history[-1].get("role") == "user":
                session.history.pop()      # nothing was said: do not leave a dangling user message
            session.trim(cfg.history_max_messages)

    # ------------------------------------------------------------------ TTS
    async def speak(self, sentences: AsyncIterator[str]) -> AsyncIterator[bytes]:
        """Synthesizes sentences with up to 3 in flight and yields PCM in order, as soon as ready."""
        q: asyncio.Queue = asyncio.Queue(maxsize=3)

        async def producer() -> None:
            try:
                async for s in sentences:
                    await q.put(asyncio.create_task(self.tts.synth(s)))
                await q.put(None)
            except asyncio.CancelledError:
                raise
            except Exception as e:
                await q.put(e)

        prod = asyncio.create_task(producer())
        try:
            while True:
                item = await q.get()
                if item is None:
                    return
                if isinstance(item, Exception):
                    raise item
                pcm = await item
                if pcm:
                    yield pcm
        finally:
            prod.cancel()
            await asyncio.gather(prod, return_exceptions=True)
            while not q.empty():
                it = q.get_nowait()
                if isinstance(it, asyncio.Task):
                    it.cancel()
                    await asyncio.gather(it, return_exceptions=True)
            await _aclose(sentences)

    async def say(self, text: str) -> AsyncIterator[bytes]:
        async def gen():
            for s in self._sentences(text):
                c = clean_for_speech(s)
                if speakable(c):
                    yield c
        async for pcm in self.speak(gen()):
            yield pcm


async def _aclose(agen) -> None:
    close = getattr(agen, "aclose", None)
    if close:
        try:
            await close()
        except Exception:
            pass
