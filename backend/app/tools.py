"""Tool-call interface between the language model and the robot.

GPT never touches hardware. It can only ask for one of the tools below; the request goes to
app.robot_bridge, which calls the robot's own REST API. The robot validates every argument and
every safety rule itself and answers with what really happened.

A tool only counts as successful if its handler returns {"ok": True, "executed": True, ...}.
Until handlers are registered (robot not configured) every tool reports not_implemented, and the
conversation layer makes sure the robot never claims an action happened.
"""
from __future__ import annotations

import json
import logging
import re
from typing import Any, Awaitable, Callable, Optional

log = logging.getLogger("voice.tools")

Handler = Callable[[dict], Awaitable[dict]]

NOT_IMPLEMENTED_MESSAGE = (
    "NOT EXECUTED. The robot is not connected to the backend (ROBOT_WEB_PASSWORD not configured or robot "
    "unreachable). Nothing happened. Tell the user honestly that you cannot do it right now. Never say it was done."
)

_EMPTY = {"type": "object", "properties": {}, "additionalProperties": False}

TOOL_SPECS: list[dict] = [
    {"name": "get_environment",
     "description": "Read the real room temperature (Celsius) and humidity from the robot's SHT3X sensor.",
     "parameters": _EMPTY},
    {"name": "set_alarm",
     "description": "Set the robot's daily wake-up alarm (UK local time, 24-hour clock). "
                    "Example: 'wake me up at seven' -> hour 7, minute 0.",
     "parameters": {"type": "object", "properties": {
         "hour": {"type": "integer", "minimum": 0, "maximum": 23},
         "minute": {"type": "integer", "minimum": 0, "maximum": 59}},
         "required": ["hour", "minute"], "additionalProperties": False}},
    {"name": "cancel_alarm", "description": "Turn the daily alarm off.", "parameters": _EMPTY},
    {"name": "snooze_alarm",
     "description": "Snooze the alarm that is ringing right now. The robot allows only 2 snoozes per alarm; after that it refuses and keeps ringing (then tell the user, cheekily, to get up).",
     "parameters": {"type": "object", "properties": {"minutes": {"type": "integer", "minimum": 1, "maximum": 30}},
                    "required": ["minutes"], "additionalProperties": False}},
    {"name": "request_heating",
     "description": "Ask the SwitchBot Bot to press the heater's timer button once. ONLY call this after the user "
                    "has clearly confirmed in this conversation that they want the heating on (set confirmed=true). "
                    "The robot can confirm that the Bot pressed, but never whether the heater is actually heating.",
     "parameters": {"type": "object", "properties": {"confirmed": {"type": "boolean"}},
                    "required": ["confirmed"], "additionalProperties": False}},
    {"name": "set_target_temperature",
     "description": "Set the room temperature target used by the morning preheat (10 to 26 C).",
     "parameters": {"type": "object", "properties": {"temperature": {"type": "number", "minimum": 10, "maximum": 26}},
                    "required": ["temperature"], "additionalProperties": False}},
    {"name": "set_preheat_time",
     "description": "Set how many minutes before the alarm the room temperature is checked for preheating (5 to 180).",
     "parameters": {"type": "object", "properties": {"minutes": {"type": "integer", "minimum": 5, "maximum": 180}},
                    "required": ["minutes"], "additionalProperties": False}},
    {"name": "set_expression",
     "description": "Show a face on the robot's screen for a few seconds.",
     "parameters": {"type": "object", "properties": {"expression": {
         "type": "string", "enum": ["happy", "excited", "sleepy", "surprised", "shy", "cold", "thinking"]}},
         "required": ["expression"], "additionalProperties": False}},
    {"name": "move_robot",
     "description": "Make a small body movement on the desk. The robot has no obstacle sensors: short moves only.",
     "parameters": {"type": "object", "properties": {
         "direction": {"type": "string", "enum": ["forward", "backward", "left", "right", "wiggle", "dance", "stop"]},
         "duration_ms": {"type": "integer", "minimum": 100, "maximum": 1500}},
         "required": ["direction"], "additionalProperties": False}},
    {"name": "sleep_robot", "description": "Put the robot to sleep (sleeping face, quiet).", "parameters": _EMPTY},
    {"name": "get_robot_status",
     "description": "Get the robot's current state: alarm, heating settings, Wi-Fi, Bluetooth and errors.",
     "parameters": _EMPTY},
]

TOOL_NAMES = [s["name"] for s in TOOL_SPECS]


class ToolRegistry:
    def __init__(self) -> None:
        self._specs = {s["name"]: s for s in TOOL_SPECS}
        self._handlers: dict[str, Handler] = {}

    def register_handler(self, name: str, handler: Handler) -> None:
        if name not in self._specs:
            raise KeyError(name)
        self._handlers[name] = handler

    def unregister_handler(self, name: str) -> None:
        self._handlers.pop(name, None)

    def unregister_all(self) -> None:
        self._handlers.clear()

    def is_implemented(self, name: str) -> bool:
        return name in self._handlers

    def openai_tools(self) -> list[dict]:
        return [{"type": "function", "function": s} for s in self._specs.values()]

    def status(self) -> list[dict]:
        return [{"name": n, "implemented": n in self._handlers, "description": s["description"]}
                for n, s in self._specs.items()]

    async def execute(self, name: str, raw_args: Any) -> dict:
        """Always returns a dict with ok/executed. Never raises."""
        if name not in self._specs:
            return {"ok": False, "executed": False, "status": "unknown_tool", "message": f"No such tool: {name}"}
        try:
            args = json.loads(raw_args) if isinstance(raw_args, str) and raw_args.strip() else (raw_args or {})
            if not isinstance(args, dict):
                raise ValueError("arguments must be an object")
        except ValueError as e:
            return {"ok": False, "executed": False, "status": "bad_arguments", "message": f"Invalid arguments: {e}"}

        handler: Optional[Handler] = self._handlers.get(name)
        if handler is None:
            log.info("tool %s called but not implemented (args=%s)", name, args)
            return {"ok": False, "executed": False, "status": "not_implemented", "message": NOT_IMPLEMENTED_MESSAGE}
        try:
            result = await handler(args)
        except Exception as e:  # a broken handler must not look like success
            log.exception("tool %s failed", name)
            return {"ok": False, "executed": False, "status": "error", "message": f"Tool failed: {type(e).__name__}"}
        if not isinstance(result, dict) or result.get("ok") is not True or result.get("executed") is not True:
            out = dict(result) if isinstance(result, dict) else {}
            out.update({"ok": False, "executed": False})
            out.setdefault("status", "failed")
            return out
        return result


registry = ToolRegistry()

# --- honest-reply guard ------------------------------------------------------------------------
_DONE_VERBS = r"(设置|设定|设好|定好|调好|按下|按好|打开|开启|关闭|关掉|关上|完成|搞定|办好|安排好|设了|定了|开了|关了|按了|查到|测到|读到)"
_SUCCESS_CLAIM = re.compile(
    r"已经?[^。！？\n]{0,6}" + _DONE_VERBS
    + r"|" + _DONE_VERBS + r"[^。！？\n，,]{0,8}(了|啦|喽|好了|成功)"
    + r"|搞定|没问题，?(已|马上)|成功"
    + r"|\b(i(?:'ve| have)|has been|have been|is now|it's|it is|all) (set|done|pressed|turned|switched|scheduled|on)\b"
    + r"|\b(done|all set|alarm set|timer set|heating is on|heater is on)\b|\bsuccessfully\b",
    re.I,
)
_NEGATION = re.compile(
    r"没(有)?(能|办法)?|无法|不能|不会|还不|还没|尚未|未能|做不到|暂时不|暂不|不行|抱歉|对不起|可惜|失败"
    r"|\b(can't|cannot|can not|couldn't|unable|not yet|isn't|aren't|wasn't|hasn't|haven't|don't|didn't|won't|sorry|unfortunately)\b",
    re.I,
)


def claims_success_falsely(reply: str) -> bool:
    """True when the text sounds like 'done!' without any hedge/negation."""
    return bool(_SUCCESS_CLAIM.search(reply)) and not _NEGATION.search(reply)


def honest_failure_reply(chinese: bool, failed_tools: list[str]) -> str:
    if chinese:
        return "抱歉，这件事我没有做成，刚才并没有真正执行。"
    return "Sorry, that didn't work, so nothing was actually done."
