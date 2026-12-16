"""Chat model access (OpenAI-compatible /chat/completions), streaming with tool-call support."""
from __future__ import annotations

import json
import logging
from typing import Any, AsyncIterator

import httpx

from .config import Settings
from .errors import UpstreamError, describe_http_error

log = logging.getLogger("voice.llm")


class OpenAICompatLLM:
    def __init__(self, cfg: Settings, client: httpx.AsyncClient):
        self.cfg = cfg
        self.client = client

    def _payload(self, messages: list[dict], tools: list[dict] | None, stream: bool) -> dict:
        cfg = self.cfg
        p: dict[str, Any] = {
            "model": cfg.llm_model,
            "messages": messages,
            "temperature": cfg.llm_temperature,
            "max_tokens": cfg.llm_max_tokens,
            "stream": stream,
        }
        if tools:
            p["tools"] = tools
            p["tool_choice"] = "auto"
        return p

    async def chat(self, messages: list[dict], tools: list[dict] | None = None) -> AsyncIterator[dict]:
        """Yields {"type":"text","text":...} events, then one {"type":"done","tool_calls":[...],"content":str}."""
        cfg = self.cfg
        if not cfg.llm_api_key:
            raise UpstreamError("llm", "LLM_API_KEY is not configured on the backend", 503)
        url = f"{cfg.llm_base_url}/chat/completions"
        headers = {"Authorization": f"Bearer {cfg.llm_api_key}"}

        for attempt in (1, 2):
            started = False
            try:
                if cfg.llm_stream:
                    async for ev in self._stream(url, headers, messages, tools):
                        started = True
                        yield ev
                else:
                    async for ev in self._oneshot(url, headers, messages, tools):
                        started = True
                        yield ev
                return
            except UpstreamError as e:
                if started or not e.transient or attempt == 2:
                    raise
                log.warning("llm transient failure (%s), retrying", e.detail)
            except httpx.TimeoutException:
                if started or attempt == 2:
                    raise UpstreamError("llm", "timeout", 504)
                log.warning("llm timeout, retrying")
            except httpx.TransportError as e:
                if started or attempt == 2:
                    raise UpstreamError("llm", f"network error: {type(e).__name__}", 502)
                log.warning("llm network error, retrying")

    async def _oneshot(self, url, headers, messages, tools) -> AsyncIterator[dict]:
        r = await self.client.post(url, headers=headers, json=self._payload(messages, tools, False),
                                   timeout=self.cfg.llm_timeout_s)
        if r.status_code != 200:
            raise UpstreamError.from_response("llm", r)
        try:
            msg = r.json()["choices"][0]["message"]
        except (ValueError, KeyError, IndexError):
            raise UpstreamError("llm", "unexpected response format", 502)
        content = msg.get("content") or ""
        if content:
            yield {"type": "text", "text": content}
        yield {"type": "done", "content": content, "tool_calls": _norm_tool_calls(msg.get("tool_calls"))}

    async def _stream(self, url, headers, messages, tools) -> AsyncIterator[dict]:
        content_parts: list[str] = []
        calls: dict[int, dict] = {}
        async with self.client.stream("POST", url, headers=headers, json=self._payload(messages, tools, True),
                                      timeout=httpx.Timeout(self.cfg.llm_timeout_s, connect=10)) as r:
            if r.status_code != 200:
                await r.aread()
                raise UpstreamError.from_response("llm", r)
            async for line in r.aiter_lines():
                if not line.startswith("data:"):
                    continue
                data = line[5:].strip()
                if data == "[DONE]":
                    break
                try:
                    chunk = json.loads(data)
                    choice = (chunk.get("choices") or [{}])[0]
                except ValueError:
                    continue
                delta = choice.get("delta") or {}
                txt = delta.get("content")
                if txt:
                    content_parts.append(txt)
                    yield {"type": "text", "text": txt}
                for tc in delta.get("tool_calls") or []:
                    slot = calls.setdefault(tc.get("index", 0), {"id": "", "name": "", "arguments": ""})
                    if tc.get("id"):
                        slot["id"] = tc["id"]
                    fn = tc.get("function") or {}
                    if fn.get("name"):
                        slot["name"] += fn["name"]
                    if fn.get("arguments"):
                        slot["arguments"] += fn["arguments"]
        tool_calls = [
            {"id": c["id"] or f"call_{i}", "name": c["name"], "arguments": c["arguments"]}
            for i, c in sorted(calls.items()) if c["name"]
        ]
        yield {"type": "done", "content": "".join(content_parts), "tool_calls": tool_calls}


def _norm_tool_calls(raw) -> list[dict]:
    out = []
    for i, c in enumerate(raw or []):
        fn = c.get("function") or {}
        if fn.get("name"):
            out.append({"id": c.get("id") or f"call_{i}", "name": fn["name"], "arguments": fn.get("arguments") or ""})
    return out


class MockLLM:
    """Offline stand-in. Echoes politely; asking for an alarm triggers the (unimplemented) tool path."""

    def __init__(self, cfg: Settings):
        self.cfg = cfg

    async def chat(self, messages: list[dict], tools: list[dict] | None = None) -> AsyncIterator[dict]:
        last = messages[-1]
        if last["role"] == "tool":
            text = "Sorry, I could not actually set the alarm."
            yield {"type": "text", "text": text}
            yield {"type": "done", "content": text, "tool_calls": []}
            return
        user = last.get("content", "")
        if tools and ("闹钟" in user or "alarm" in user.lower()):
            yield {"type": "done", "content": "", "tool_calls": [
                {"id": "call_mock", "name": "set_alarm", "arguments": json.dumps({"hour": 7, "minute": 0})}]}
            return
        text = f"I heard you say: {user}. I am Companion in offline test mode."
        yield {"type": "text", "text": text}
        yield {"type": "done", "content": text, "tool_calls": []}


def make_llm(cfg: Settings, client: httpx.AsyncClient):
    if cfg.llm_provider == "mock":
        return MockLLM(cfg)
    if cfg.llm_provider == "rules":
        from .rules import RuleLLM
        return RuleLLM(cfg)
    return OpenAICompatLLM(cfg, client)
