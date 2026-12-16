"""Executes GPT tool calls on the real robot through its REST API (HTTP Basic auth, LAN only).

The robot's address is taken from ROBOT_HOST, or else from the voice request that is currently
being answered (the ESP32 is the HTTP client, so its IP is request.client.host).
Every result reports what the robot itself said. Nothing is assumed:
  * a refused or failed request is ok=False / executed=False
  * a SwitchBot press is only "executed" when the Bot acknowledged it, and even then the heater's
    real state stays unknown - the message tells the model so.
"""
from __future__ import annotations

import asyncio
import logging
import time
from contextvars import ContextVar
from typing import Any, Optional

import httpx

from .config import Settings
from .tools import ToolRegistry

log = logging.getLogger("voice.robot")

current_robot_host: ContextVar[Optional[str]] = ContextVar("current_robot_host", default=None)
_last_seen_host: Optional[str] = None


def note_robot_host(host: Optional[str]) -> None:
    """Called for every request that comes from the robot."""
    global _last_seen_host
    if host and host not in ("testclient",):
        _last_seen_host = host
        current_robot_host.set(host)


def _fail(status: str, message: str, **extra) -> dict:
    return {"ok": False, "executed": False, "status": status, "message": message, **extra}


def _done(message: str, **extra) -> dict:
    return {"ok": True, "executed": True, "status": "done", "message": message, **extra}


class RobotBridge:
    def __init__(self, cfg: Settings, client: httpx.AsyncClient):
        self.cfg = cfg
        self.client = client

    # ------------------------------------------------------------------ transport
    def base_url(self) -> Optional[str]:
        host = self.cfg.robot_host or current_robot_host.get() or _last_seen_host
        if not host:
            return None
        return f"http://{host}:{self.cfg.robot_port}"

    async def _call(self, method: str, path: str, body: Optional[dict] = None) -> tuple[int, dict]:
        base = self.base_url()
        if not base:
            raise ConnectionError("robot address unknown (set ROBOT_HOST or talk to the robot once)")
        r = await self.client.request(method, base + path, json=body if method == "POST" else None,
                                      auth=(self.cfg.robot_user, self.cfg.robot_web_password), timeout=6.0)
        try:
            data = r.json()
        except ValueError:
            data = {"message": r.text[:200]}
        if not isinstance(data, dict):
            data = {"data": data}
        return r.status_code, data

    async def _post_action(self, path: str, body: dict) -> dict:
        try:
            code, data = await self._call("POST", path, body)
        except (httpx.HTTPError, ConnectionError) as e:
            return _fail("robot_unreachable", f"Could not reach the robot: {type(e).__name__}. Nothing happened.")
        msg = str(data.get("message", ""))
        if code == 401:
            return _fail("auth", "The robot rejected the backend password (ROBOT_WEB_PASSWORD). Nothing happened.")
        if code in (200, 202) and data.get("success") is True:
            return _done(msg or "done")
        return _fail("refused", f"The robot refused: {msg or 'HTTP %d' % code}. Nothing happened.")

    # ------------------------------------------------------------------ tools
    async def get_environment(self, args: dict) -> dict:
        try:
            code, d = await self._call("GET", "/api/environment")
        except (httpx.HTTPError, ConnectionError) as e:
            return _fail("robot_unreachable", f"Could not reach the robot: {type(e).__name__}")
        if code != 200:
            return _fail("refused", f"HTTP {code}")
        if not d.get("valid"):
            return _fail("sensor_invalid", f"The temperature sensor has no valid reading ({d.get('error', 'unknown')}). "
                                           "Do not guess a temperature.")
        return _done("Real sensor reading", temperature_c=round(float(d["temperature"]), 1),
                     humidity_percent=round(float(d["humidity"])), age_s=d.get("age_s"))

    async def set_alarm(self, args: dict) -> dict:
        h, m = args.get("hour"), args.get("minute")
        if not isinstance(h, int) or not isinstance(m, int) or not (0 <= h <= 23 and 0 <= m <= 59):
            return _fail("bad_arguments", "hour 0-23 and minute 0-59 are required")
        return await self._post_action("/api/alarm", {"hour": h, "minute": m})

    async def cancel_alarm(self, args: dict) -> dict:
        return await self._post_action("/api/alarm/cancel", {})

    async def snooze_alarm(self, args: dict) -> dict:
        m = args.get("minutes", 5)
        if not isinstance(m, int) or not 1 <= m <= 30:
            return _fail("bad_arguments", "minutes must be 1-30")
        return await self._post_action("/api/alarm/snooze", {"minutes": m})

    async def set_target_temperature(self, args: dict) -> dict:
        t = args.get("temperature")
        if not isinstance(t, (int, float)) or not 10 <= t <= 26:
            return _fail("bad_arguments", "temperature must be 10-26 C")
        return await self._post_action("/api/settings", {"target_temperature": float(t)})

    async def set_preheat_time(self, args: dict) -> dict:
        m = args.get("minutes")
        if not isinstance(m, int) or not 5 <= m <= 180:
            return _fail("bad_arguments", "minutes must be 5-180")
        return await self._post_action("/api/settings", {"preheat_minutes": m})

    async def set_expression(self, args: dict) -> dict:
        e = args.get("expression")
        if not isinstance(e, str):
            return _fail("bad_arguments", "expression required")
        return await self._post_action("/api/expression", {"expression": e})

    async def move_robot(self, args: dict) -> dict:
        d = args.get("direction")
        ms = args.get("duration_ms", 600)
        if not isinstance(d, str) or not isinstance(ms, int) or not 0 <= ms <= 1500:
            return _fail("bad_arguments", "direction and duration_ms (<= 1500) required")
        return await self._post_action("/api/motor", {"direction": d, "duration_ms": ms})

    async def sleep_robot(self, args: dict) -> dict:
        return await self._post_action("/api/sleep", {})

    async def get_robot_status(self, args: dict) -> dict:
        try:
            code, s = await self._call("GET", "/api/status")
        except (httpx.HTTPError, ConnectionError) as e:
            return _fail("robot_unreachable", f"Could not reach the robot: {type(e).__name__}")
        if code != 200:
            return _fail("refused", f"HTTP {code}")
        keep = {k: s.get(k) for k in ("state", "time_valid", "local_time", "alarm", "heating", "environment", "node")}
        b = s.get("bot") or {}
        keep["bluetooth"] = {k: b.get(k) for k in ("activity", "press_state", "detail")}
        keep["wifi_rssi"] = (s.get("wifi") or {}).get("rssi")
        return _done("Current robot status", robot=keep)

    async def request_heating(self, args: dict) -> dict:
        if args.get("confirmed") is not True:
            return _fail("needs_confirmation", "Ask the user whether they want the heating on and wait for a clear yes.")
        try:
            code, d = await self._call("POST", "/api/bot/press", {"source": "voice"})
        except (httpx.HTTPError, ConnectionError) as e:
            return _fail("robot_unreachable", f"Could not reach the robot: {type(e).__name__}. Outcome unknown. Check the timer and do not retry.")
        if code != 202 or d.get("success") is not True:
            return _fail("refused", f"Heating press refused by the robot: {d.get('message', code)}. Nothing was pressed.")
        if d.get("transport") == "node":
            return _fail("requested", "One timer request queued. Node acceptance and temperature rise are unverified. "
                         "Do not retry. Check the heater status later.", press_state="REQUESTED", heater_state="unknown")
        # follow the BLE worker until it reaches a final state
        deadline = time.monotonic() + self.cfg.robot_bot_timeout_s
        st: dict[str, Any] = {}
        while time.monotonic() < deadline:
            await asyncio.sleep(0.5)
            try:
                _, st = await self._call("GET", "/api/bot/status")
            except (httpx.HTTPError, ConnectionError):
                continue
            if not st.get("busy") and st.get("press_state") in ("PHYSICAL_STATE_UNKNOWN", "FAILED"):
                break
        state = st.get("press_state", "unknown")
        if state == "PHYSICAL_STATE_UNKNOWN" and st.get("acknowledged") is True:
            return _done("The SwitchBot pressed the heater's timer button and confirmed it. The robot cannot see "
                         "whether the heater is actually heating: say the button was pressed, not that the room is warm.",
                         press_state=state, heater_state="unknown")
        if state == "PHYSICAL_STATE_UNKNOWN":
            return _fail("unconfirmed", "The command was sent but the SwitchBot did not confirm. It may or may not have "
                                        "pressed. Tell the user to check the heater; do not press again.",
                         press_state=state)
        if state == "FAILED":
            return _fail("failed", f"SwitchBot press failed: {st.get('detail', '')}. Nothing was pressed.", press_state=state)
        return _fail("timeout", "No result from the SwitchBot in time. Tell the user to check the heater.", press_state=state)


# ---------------------------------------------------------------------- live context
def _num(v, fmt="{:.1f}"):
    return fmt.format(v) if isinstance(v, (int, float)) and not isinstance(v, bool) else None


def summarize_status(s: dict) -> Optional[str]:
    """Turns /api/status into a few plain lines for the system prompt. Only facts the robot reported."""
    if not isinstance(s, dict):
        return None
    lines = []
    env = s.get("environment") or {}
    ins = s.get("insight") or {}
    if env.get("valid"):
        t, h = _num(env.get("temperature")), _num(env.get("humidity"), "{:.0f}")
        part = f"Room {t} C"
        if h:
            part += f", humidity {h}%"
        if ins.get("comfort") and ins.get("comfort") != "unknown":
            part += f" ({ins['comfort']} for her target"
            tgt = _num((s.get("heating") or {}).get("target_temperature"))
            part += f" of {tgt} C)" if tgt else ")"
        tr = _num(ins.get("trend_c_per_hour"), "{:+.1f}")
        if tr:
            part += f", trend {tr} C per hour"
        lines.append(part + ".")
    else:
        lines.append("Temperature sensor not valid right now: do not state a room temperature.")
    hc = ins.get("heater_check") or {}
    verdict = hc.get("verdict")
    node = s.get("node") or {}
    if node.get("configured"):
        if not node.get("reachable") or not node.get("radiator_valid"):
            lines.append("Radiator sensor unavailable. Heating and timer state unknown.")
        else:
            lines.append(f"Near radiator {node.get('radiator_c')} C. Rise check {node.get('verdict')}. "
                         "This is separate from room temperature. Timer position unknown.")
    elif verdict and verdict != "none":
        msg = {"watching": "the heater button was pressed recently; still waiting to see if the room warms",
               "confirmed": "after the last heater press the room warmed up, so the heater seems to be on",
               "no_rise": "after the last heater press the room did NOT warm up: the heater is probably off",
               "fell": "after the last heater press the room got colder: the press may have switched it off",
               "no_data": "the heater press could not be checked (no temperature data)"}.get(verdict, verdict)
        if hc.get("timer_ended"):
            msg += "; the room is cooling again, timer position is unknown"
        lines.append(f"Heater check (inferred from temperature, not measured): {msg}.")
    a = s.get("alarm") or {}
    if a.get("locked"):
        lines.append("Catch Me active. Use the physical pad only. Hold 2 seconds to finish.")
    if a.get("ringing"):
        lines.append("The alarm is ringing right now.")
    elif a.get("enabled") and a.get("next"):
        lines.append(f"Alarm set, next ring {a['next']}.")
    elif "enabled" in a:
        lines.append("No alarm is set.")
    bond = ins.get("bond")
    if isinstance(bond, int):
        mood = "feels ignored" if bond < 25 else "is very fond of her" if bond > 70 else "is fine"
        lines.append(f"Your bond meter is {bond}/100 (you {mood}).")
    return "\n".join(lines) if lines else None


class ContextCache:
    """Cached live snapshot; a slow or missing robot costs at most ~1.5 s once per TTL."""

    def __init__(self, bridge: "RobotBridge", ttl_s: float):
        self.bridge, self.ttl = bridge, ttl_s
        self._at = 0.0
        self._val: Optional[str] = None

    async def __call__(self) -> Optional[str]:
        now = time.monotonic()
        if self._at and now - self._at < self.ttl:
            return self._val
        self._at = now
        try:
            base = self.bridge.base_url()
            if not base:
                self._val = None
                return None
            r = await self.bridge.client.get(base + "/api/status", timeout=1.5,
                                             auth=(self.bridge.cfg.robot_user, self.bridge.cfg.robot_web_password))
            self._val = summarize_status(r.json()) if r.status_code == 200 else None
        except (httpx.HTTPError, ValueError):
            self._val = None
        return self._val


def install(registry: ToolRegistry, cfg: Settings, client: httpx.AsyncClient) -> Optional[RobotBridge]:
    """Registers real handlers when the robot password is configured; otherwise tools stay honest no-ops."""
    if not cfg.robot_web_password:
        log.warning("ROBOT_WEB_PASSWORD is empty: robot tools stay disabled (the robot will say it cannot do it)")
        return None
    bridge = RobotBridge(cfg, client)
    for name in ("get_environment", "set_alarm", "cancel_alarm", "snooze_alarm", "request_heating",
                 "set_target_temperature", "set_preheat_time", "set_expression", "move_robot", "sleep_robot",
                 "get_robot_status"):
        registry.register_handler(name, getattr(bridge, name))
    log.info("robot tools enabled (robot address: %s)", cfg.robot_host or "taken from each voice request")
    return bridge
