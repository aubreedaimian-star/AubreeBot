"""Fixed question/answer mode (LLM_PROVIDER=rules): no network, no API.

Answers come from backend/dialog.json, which you can edit while the server runs (it is re-read when
the file changes).  Format:

{
  "rules": [
    {"keywords": ["你好", "hello"], "zh": "你好呀！", "en": "Hi there!"}
  ],
  "fallback": {"zh": ["..."], "en": ["..."]}
}

* A rule matches when any keyword occurs in what the robot heard. The longest matching keyword wins;
  ties go to the earlier rule. English keywords match whole words, Chinese ones match anywhere.
* "zh" / "en" can be a string or a list of strings (a list is rotated so repeated questions vary).
* Placeholders: {name} robot name, {time} current time, {date} today's date.
"""
from __future__ import annotations

import json
import re
from datetime import datetime
from pathlib import Path
from typing import AsyncIterator

from .config import BACKEND_DIR, Settings
from .text import is_chinese

_T2S = dict(zip("們麼嗎點時間現幾說講謝鬧鐘溫氣聽見開關歡樂個誰來會為這還話語歲級沒燈電視難過興啟動幫請問題號聲麥風書",
                "们么吗点时间现几说讲谢闹钟温气听见开关欢乐个谁来会为这还话语岁级没灯电视难过兴启动帮请问题号声麦风书"))
_PUNCT = re.compile(r"[\s。，、,.!！?？~～…:：;；\"'“”‘’()（）\-]+")


def _norm_zh(t: str) -> str:
    return _PUNCT.sub("", "".join(_T2S.get(c, c) for c in t)).lower()


def _norm_en(t: str) -> str:
    return " " + _PUNCT.sub(" ", t.lower()).strip() + " "


def _is_ascii_kw(k: str) -> bool:
    return all(ord(c) < 128 for c in k)


class Dialog:
    def __init__(self, path: Path, robot_name: str):
        self.path = path
        self.name = robot_name
        self._mtime = -1.0
        self._data: dict = {"rules": [], "fallback": {}}
        self._rot: dict = {}

    def _load(self) -> None:
        try:
            m = self.path.stat().st_mtime
        except OSError:
            return
        if m != self._mtime:
            with open(self.path, encoding="utf-8") as f:
                self._data = json.load(f)
            self._mtime = m

    def _pick(self, key: str, val) -> str:
        if isinstance(val, list) and val:
            i = self._rot.get(key, 0)
            self._rot[key] = i + 1
            return str(val[i % len(val)])
        return str(val or "")

    def _fill(self, text: str, zh: bool) -> str:
        now = datetime.now()
        if zh:
            t = f"{now.hour}点{now.minute:02d}分" if now.minute else f"{now.hour}点整"
            d = f"{now.month}月{now.day}日，星期{'一二三四五六日'[now.weekday()]}"
        else:
            t = now.strftime("%H:%M")
            d = now.strftime("%A, %B %d")
        return text.replace("{name}", self.name).replace("{time}", t).replace("{date}", d)

    def reply(self, heard: str) -> str:
        self._load()
        zh = is_chinese(heard)
        lang = "zh" if zh else "en"
        zh_text, en_text = _norm_zh(heard), _norm_en(heard)
        best, best_score = None, (0, -1)
        for idx, rule in enumerate(self._data.get("rules", [])):
            for kw in rule.get("keywords", []):
                k = kw.strip().lower()
                if not k:
                    continue
                pos = en_text.rfind(f" {k} ") if _is_ascii_kw(k) else zh_text.rfind(_norm_zh(k))
                # longest keyword wins; on a tie the one said later wins ("你好，今天天气怎么样" -> weather, not hello)
                if pos >= 0 and (len(k), pos) > best_score:
                    best, best_score = (idx, rule), (len(k), pos)
        if best:
            idx, rule = best
            val = rule.get(lang) or rule.get("zh" if lang == "en" else "en")
            return self._fill(self._pick(f"r{idx}{lang}", val), zh)
        fb = self._data.get("fallback", {})
        return self._fill(self._pick(f"fb{lang}", fb.get(lang) or fb.get("zh") or fb.get("en") or ""), zh)


class RuleLLM:
    def __init__(self, cfg: Settings):
        path = Path(cfg.dialog_file) if cfg.dialog_file else BACKEND_DIR / "dialog.json"
        self.dialog = Dialog(path, cfg.robot_name)

    async def chat(self, messages: list[dict], tools: list[dict] | None = None) -> AsyncIterator[dict]:
        user = next((m.get("content") or "" for m in reversed(messages) if m.get("role") == "user"), "")
        text = self.dialog.reply(user)
        yield {"type": "text", "text": text}
        yield {"type": "done", "content": text, "tool_calls": []}
