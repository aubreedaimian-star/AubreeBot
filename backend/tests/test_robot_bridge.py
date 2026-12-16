"""RobotBridge against a fake robot REST API (httpx.MockTransport): real request building, auth and honesty rules."""
import asyncio
import base64
import json

import httpx
import pytest

from app import robot_bridge
from app.config import load_settings
from app.tools import ToolRegistry


class FakeRobot:
    def __init__(self):
        self.calls = []
        self.bot_status = {"busy": False, "press_state": "PHYSICAL_STATE_UNKNOWN", "acknowledged": True}
        self.press_code = 202
        self.env = {"valid": True, "temperature": 17.26, "humidity": 48.4, "age_s": 2}

    def handler(self, req: httpx.Request) -> httpx.Response:
        auth = req.headers.get("authorization", "")
        body = json.loads(req.content) if req.content else None
        self.calls.append((req.method, req.url.path, body, auth))
        if auth != "Basic " + base64.b64encode(b"companion:correct-horse").decode():
            return httpx.Response(401, json={"success": False, "message": "auth"})
        p = req.url.path
        if p == "/api/environment":
            return httpx.Response(200, json=self.env)
        if p == "/api/bot/press":
            if self.press_code == 202:
                return httpx.Response(202, json={"success": True, "message": "press requested", "heater_state": "unknown"})
            return httpx.Response(409, json={"success": False, "message": "heating control is disabled"})
        if p == "/api/bot/status":
            return httpx.Response(200, json=self.bot_status)
        if p == "/api/motor" and body["duration_ms"] > 1500:
            return httpx.Response(400, json={"success": False, "message": "too long"})
        if p == "/api/status":
            return httpx.Response(200, json={"state": "IDLE", "alarm": {"enabled": True}, "bot": {"mac": "x"},
                                             "wifi": {"rssi": -50, "password": "MUST_NOT_LEAK"}})
        return httpx.Response(200, json={"success": True, "message": "ok"})


def make(password="correct-horse", **env):
    robot = FakeRobot()
    e = {"ROBOT_HOST": "192.168.1.50", "ROBOT_WEB_PASSWORD": password, "ROBOT_BOT_TIMEOUT_S": "3"}
    e.update(env)
    cfg = load_settings(env=e)
    client = httpx.AsyncClient(transport=httpx.MockTransport(robot.handler))
    reg = ToolRegistry()
    bridge = robot_bridge.install(reg, cfg, client)
    return robot, reg, bridge


def run(coro):
    return asyncio.run(coro)


def test_not_installed_without_password():
    robot, reg, bridge = make(password="")
    assert bridge is None
    r = run(reg.execute("set_alarm", '{"hour": 7, "minute": 0}'))
    assert r["executed"] is False and r["status"] == "not_implemented" and robot.calls == []


def test_set_alarm_calls_robot_with_auth():
    robot, reg, _ = make()
    r = run(reg.execute("set_alarm", '{"hour": 6, "minute": 45}'))
    assert r["ok"] is True and r["executed"] is True
    m, path, body, _ = robot.calls[0]
    assert (m, path, body) == ("POST", "/api/alarm", {"hour": 6, "minute": 45})


def test_bad_arguments_never_reach_robot():
    robot, reg, _ = make()
    assert run(reg.execute("set_alarm", '{"hour": 25, "minute": 0}'))["executed"] is False
    assert run(reg.execute("move_robot", '{"direction": "forward", "duration_ms": 9000}'))["executed"] is False
    assert run(reg.execute("set_target_temperature", '{"temperature": 40}'))["executed"] is False
    assert robot.calls == []


def test_wrong_password_is_failure():
    robot, reg, _ = make(password="wrong-password")
    r = run(reg.execute("cancel_alarm", "{}"))
    assert r["executed"] is False and r["status"] == "auth"


def test_environment_real_values_and_invalid_sensor():
    robot, reg, _ = make()
    r = run(reg.execute("get_environment", "{}"))
    assert r["executed"] is True and r["temperature_c"] == 17.3 and r["humidity_percent"] == 48
    robot.env = {"valid": False, "error": "no SHT3X"}
    r = run(reg.execute("get_environment", "{}"))
    assert r["executed"] is False and r["status"] == "sensor_invalid"


def test_heating_needs_confirmation():
    robot, reg, _ = make()
    r = run(reg.execute("request_heating", '{"confirmed": false}'))
    assert r["executed"] is False and r["status"] == "needs_confirmation" and robot.calls == []


def test_heating_acknowledged_but_heater_state_unknown():
    robot, reg, _ = make()
    r = run(reg.execute("request_heating", '{"confirmed": true}'))
    assert r["executed"] is True and r["heater_state"] == "unknown"
    assert "cannot see" in r["message"]
    assert [c[1] for c in robot.calls].count("/api/bot/press") == 1      # never retried


def test_heating_unacknowledged_is_not_success_and_not_retried():
    robot, reg, _ = make()
    robot.bot_status = {"busy": False, "press_state": "PHYSICAL_STATE_UNKNOWN", "acknowledged": False}
    r = run(reg.execute("request_heating", '{"confirmed": true}'))
    assert r["executed"] is False and r["status"] == "unconfirmed"
    assert [c[1] for c in robot.calls].count("/api/bot/press") == 1


def test_heating_failed_and_refused():
    robot, reg, _ = make()
    robot.bot_status = {"busy": False, "press_state": "FAILED", "detail": "Bot not found"}
    assert run(reg.execute("request_heating", '{"confirmed": true}'))["status"] == "failed"
    robot.press_code = 409
    r = run(reg.execute("request_heating", '{"confirmed": true}'))
    assert r["executed"] is False and "disabled" in r["message"]


def test_status_does_not_forward_unexpected_fields():
    robot, reg, _ = make()
    r = run(reg.execute("get_robot_status", "{}"))
    assert r["executed"] is True and "MUST_NOT_LEAK" not in json.dumps(r)


def test_robot_host_from_request():
    robot, reg, bridge = make(ROBOT_HOST="")
    robot_bridge._last_seen_host = None
    assert run(reg.execute("sleep_robot", "{}"))["status"] == "robot_unreachable"
    robot_bridge.note_robot_host("10.0.0.7")
    assert bridge.base_url() == "http://10.0.0.7:80"
    assert run(reg.execute("sleep_robot", "{}"))["executed"] is True


# ---------------------------------------------------------------- live context for the prompt
def test_summarize_status_reports_only_robot_facts():
    from app.robot_bridge import summarize_status
    s = {"environment": {"valid": True, "temperature": 15.24, "humidity": 41.0},
         "heating": {"target_temperature": 19.0},
         "alarm": {"enabled": True, "next": "2026-12-12 07:30", "ringing": False},
         "insight": {"comfort": "cold", "trend_c_per_hour": -0.42, "bond": 18,
                     "heater_check": {"verdict": "no_rise", "timer_ended": False}}}
    out = summarize_status(s)
    assert "Room 15.2 C" in out and "humidity 41%" in out and "cold" in out and "19.0 C" in out
    assert "-0.4 C per hour" in out
    assert "did NOT warm up" in out and "not measured" in out
    assert "07:30" in out and "feels ignored" in out


def test_summarize_status_invalid_sensor_forbids_numbers():
    from app.robot_bridge import summarize_status
    out = summarize_status({"environment": {"valid": False}, "alarm": {"enabled": False}})
    assert "do not state a room temperature" in out and "No alarm" in out
    assert "C," not in out


def test_context_cache_is_cached_and_tolerates_offline_robot():
    import asyncio
    import httpx
    from app.config import Settings
    from app.robot_bridge import RobotBridge, ContextCache
    calls = {"n": 0}

    def handler(req: httpx.Request) -> httpx.Response:
        calls["n"] += 1
        return httpx.Response(200, json={"environment": {"valid": True, "temperature": 20.0, "humidity": 50},
                                         "alarm": {"enabled": False}})

    async def run():
        async with httpx.AsyncClient(transport=httpx.MockTransport(handler)) as c:
            cfg = Settings(robot_host="10.0.0.9", robot_web_password="x" * 8)
            cache = ContextCache(RobotBridge(cfg, c), ttl_s=60)
            a = await cache()
            b = await cache()
            assert a == b and "Room 20.0 C" in a and calls["n"] == 1

        def down(req):
            raise httpx.ConnectError("offline")
        async with httpx.AsyncClient(transport=httpx.MockTransport(down)) as c:
            cache = ContextCache(RobotBridge(Settings(robot_host="10.0.0.9", robot_web_password="x" * 8), c), ttl_s=60)
            assert await cache() is None
    asyncio.run(run())
