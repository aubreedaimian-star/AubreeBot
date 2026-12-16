"""Errors that map to clean HTTP responses for the ESP32 (never contain secrets)."""
from __future__ import annotations

import asyncio
import logging
from typing import Awaitable, Callable, TypeVar

import httpx

log = logging.getLogger("voice.upstream")
T = TypeVar("T")


class UpstreamError(Exception):
    """A provider (ASR / LLM / TTS) failed. status is the HTTP status we return to the ESP32."""

    def __init__(self, stage: str, detail: str, status: int = 502, transient: bool = False):
        super().__init__(f"{stage}: {detail}")
        self.stage = stage
        self.detail = detail
        self.status = status          # what the ESP32 gets (502 bad gateway / 504 timeout)
        self.transient = transient    # worth one retry (network blip, 429, 5xx)

    @classmethod
    def from_response(cls, stage: str, resp: "httpx.Response") -> "UpstreamError":
        return cls(stage, describe_http_error(resp), 502, resp.status_code in (429, 500, 502, 503, 504))


def describe_http_error(resp: httpx.Response) -> str:
    """Short, key-free description of an upstream error response."""
    msg = ""
    try:
        j = resp.json()
        err = j.get("error", j) if isinstance(j, dict) else j
        msg = err.get("message", "") if isinstance(err, dict) else str(err)
    except Exception:
        msg = resp.text[:200]
    return f"HTTP {resp.status_code} {msg[:200]}".strip()


async def retry_async(stage: str, fn: Callable[[], Awaitable[T]], attempts: int = 2, delay: float = 0.6) -> T:
    """Retry transient failures (network errors, timeouts, 429, 5xx). Auth/bad-request errors are not retried."""
    last: Exception | None = None
    for i in range(attempts):
        try:
            return await fn()
        except UpstreamError as e:
            last = e
            if not e.transient or i == attempts - 1:
                raise
            log.warning("%s transient failure (%s), retrying", stage, e.detail)
        except (httpx.TimeoutException, asyncio.TimeoutError) as e:
            last = e
            if i == attempts - 1:
                raise UpstreamError(stage, "timeout", 504) from e
            log.warning("%s timeout, retrying", stage)
        except httpx.TransportError as e:
            last = e
            if i == attempts - 1:
                raise UpstreamError(stage, f"network error: {type(e).__name__}", 502) from e
            log.warning("%s network error %s, retrying", stage, type(e).__name__)
        await asyncio.sleep(delay)
    raise UpstreamError(stage, f"failed: {last}", 502)
