"""Text helpers for voice output: sentence splitting for streaming TTS, cleanup, language guess."""
from __future__ import annotations

import re

_EMOJI = re.compile(
    "[\U0001F000-\U0001FFFF\U00002600-\U000027BF\U0000FE0F\U0000200D\U00002B00-\U00002BFF\U00002300-\U000023FF]+",
)
_URL = re.compile(r"https?://\S+")
_MD = re.compile(r"[*_`#>|~]+")
_SPEAKABLE = re.compile(r"[0-9A-Za-zÀ-ɏ一-鿿぀-ヿ가-힯]")
_CJK = re.compile(r"[一-鿿]")
_LATIN = re.compile(r"[A-Za-z]")


def clean_for_speech(text: str) -> str:
    text = _URL.sub("", text)
    text = _EMOJI.sub("", text)
    text = re.sub(r"^\s*[-•·]\s+", "", text, flags=re.M)      # list bullets
    text = re.sub(r"^\s*\d+[.)、]\s+", "", text, flags=re.M)   # numbered lists
    text = _MD.sub("", text)
    text = re.sub(r"\s+", " ", text).strip()
    return text


def speakable(text: str) -> bool:
    return bool(_SPEAKABLE.search(text))


def is_chinese(text: str) -> bool:
    cjk = len(_CJK.findall(text))
    lat = len(_LATIN.findall(text))
    return cjk > 0 and cjk * 2.5 >= lat      # one CJK character carries ~2-3 latin letters of content


_STRONG_CJK = "。！？；…\n"
_STRONG_ASCII = "!?;"
_CLOSERS = "”’）)」』\"'"
_SOFT = "，、,：:"


class SentenceSplitter:
    """Incremental splitter. feed() returns sentences as soon as they are complete."""

    def __init__(self, min_chars: int = 6, soft_split_at: int = 36, hard_split_at: int = 90):
        self.buf = ""
        self.min_chars = min_chars
        self.soft_split_at = soft_split_at
        self.hard_split_at = hard_split_at
        self._held = ""     # too-short fragment waiting to merge with the next one

    def _emit(self, piece: str, out: list[str]) -> None:
        piece = (self._held + piece).strip()
        self._held = ""
        if not piece:
            return
        if len(piece) < self.min_chars and not out:
            self._held = piece + ("" if not piece[-1].isascii() else " ")
            return
        out.append(piece)

    def feed(self, delta: str) -> list[str]:
        self.buf += delta
        out: list[str] = []
        while True:
            cut = self._find_cut(final=False)
            if cut <= 0:
                break
            piece, self.buf = self.buf[:cut], self.buf[cut:]
            self._emit(piece, out)
        return out

    def flush(self) -> list[str]:
        out: list[str] = []
        if self.buf.strip() or self._held.strip():
            piece = (self._held + self.buf).strip()
            self.buf = ""
            self._held = ""
            if piece:
                out.append(piece)
        return out

    def _find_cut(self, final: bool) -> int:
        b = self.buf
        n = len(b)
        for i, ch in enumerate(b):
            if ch in _STRONG_CJK or ch in _STRONG_ASCII:
                j = i + 1
                while j < n and (b[j] in _CLOSERS or b[j] in _STRONG_CJK or b[j] in _STRONG_ASCII):
                    j += 1
                if j == n and not final and ch not in _STRONG_CJK and b[-1] in _CLOSERS:
                    return 0  # a closing quote may still follow
                return j
            if ch == ".":
                if i + 1 >= n:
                    return 0 if not final else n          # wait for lookahead
                nxt = b[i + 1]
                prev = b[i - 1] if i else ""
                if nxt.isspace() and not (prev.isdigit() and i >= 1 and i + 2 < n and b[i + 2].isdigit()):
                    return i + 1
            if ch in _SOFT and i + 1 >= self.soft_split_at and (n - i) > 1:
                return i + 1
        if n >= self.hard_split_at:
            sp = b.rfind(" ", 0, self.hard_split_at)
            return sp + 1 if sp > 20 else self.hard_split_at
        return 0


HALLUCINATIONS = {
    "thank you", "thanks for watching", "thank you for watching", "you", "bye", "bye bye",
    "谢谢观看", "谢谢大家", "感谢观看", "请不吝点赞订阅转发打赏支持明镜与点点栏目", "字幕由amara.org社区提供",
    "字幕by索兰娅", "中文字幕提供", "subtitles by the amara.org community",
}


def looks_like_hallucination(text: str, prompt: str = "") -> bool:
    t = re.sub(r"[\s。，,.!！?？~～…\-]+", "", text).lower()
    if not t:
        return True
    norm = {re.sub(r"[\s。，,.!！?？~～…\-]+", "", h).lower() for h in HALLUCINATIONS}
    if t in norm:
        return True
    if prompt:
        p = re.sub(r"[\s。，,.!！?？~～…\-]+", "", prompt).lower()
        if p and t in p and len(t) > 4:
            return True
    return False
