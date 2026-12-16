"""Per-device conversation memory (in RAM, expires when idle)."""
from __future__ import annotations

import asyncio
import time
from dataclasses import dataclass, field


@dataclass
class Session:
    device_id: str
    history: list[dict] = field(default_factory=list)
    last_used: float = field(default_factory=time.monotonic)
    turns: int = 0
    active: int = 0            # id of the turn currently using this session (0 = idle)
    active_since: float = 0.0

    async def begin(self, turn_id: int, wait_s: float = 5.0, stale_s: float = 120.0) -> bool:
        """Claim the session for one turn. A claim older than stale_s (client vanished) is ignored."""
        deadline = time.monotonic() + wait_s
        while self.active and time.monotonic() - self.active_since < stale_s:
            if time.monotonic() >= deadline:
                return False
            await asyncio.sleep(0.05)
        self.active = turn_id
        self.active_since = time.monotonic()
        return True

    def end(self, turn_id: int) -> None:
        if self.active == turn_id:
            self.active = 0

    def trim(self, max_messages: int) -> None:
        if len(self.history) > max_messages:
            self.history = self.history[-max_messages:]
            while self.history and self.history[0]["role"] != "user":   # never start with an orphan reply
                self.history.pop(0)


class SessionStore:
    def __init__(self, idle_minutes: int, max_messages: int):
        self.idle_s = idle_minutes * 60
        self.max_messages = max_messages
        self._s: dict[str, Session] = {}

    def get(self, device_id: str) -> Session:
        now = time.monotonic()
        for k in [k for k, v in self._s.items() if now - v.last_used > self.idle_s and not v.active]:
            del self._s[k]
        s = self._s.get(device_id)
        if s is None:
            s = self._s[device_id] = Session(device_id)
        s.last_used = now
        return s

    def reset(self, device_id: str) -> bool:
        return self._s.pop(device_id, None) is not None

    def __len__(self) -> int:
        return len(self._s)
