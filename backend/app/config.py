"""Settings loaded from environment variables / backend/.env. Secrets never leave this process."""
from __future__ import annotations

import os
from dataclasses import dataclass, field, fields
from pathlib import Path
from typing import Mapping, Optional

from dotenv import load_dotenv

BACKEND_DIR = Path(__file__).resolve().parent.parent
TARGET_RATE = 16000  # PCM rate the ESP32 plays, fixed by the firmware


def _b(v: str, default: bool) -> bool:
    if v is None or v == "":
        return default
    return v.strip().lower() in ("1", "true", "yes", "on")


def _f(v: str, default: float) -> float:
    try:
        return float(v) if v not in (None, "") else default
    except ValueError:
        return default


def _i(v: str, default: int) -> int:
    try:
        return int(float(v)) if v not in (None, "") else default
    except ValueError:
        return default


@dataclass(frozen=True)
class Settings:
    host: str = "0.0.0.0"
    port: int = 8000
    device_token: str = ""
    discovery_enabled: bool = True
    discovery_port: int = 48765

    asr_provider: str = "openai"
    asr_base_url: str = "https://api.openai.com/v1"
    asr_api_key: str = field(default="", repr=False)
    asr_model: str = "gpt-4o-mini-transcribe"
    asr_language: str = ""
    asr_prompt: str = ""
    asr_timeout_s: float = 25.0
    asr_local_model: str = "base"      # faster-whisper model size/name when ASR_PROVIDER=local

    llm_provider: str = "openai"
    llm_base_url: str = "https://api.openai.com/v1"
    llm_api_key: str = field(default="", repr=False)
    llm_model: str = "gpt-4o-mini"
    llm_temperature: float = 0.8
    llm_max_tokens: int = 300
    llm_timeout_s: float = 40.0
    llm_stream: bool = True
    enable_tools: bool = True
    dialog_file: str = ""              # fixed Q&A table for LLM_PROVIDER=rules (default: backend/dialog.json)
    tool_failure_mode: str = "guarded"

    tts_provider: str = "edge"
    edge_voice_zh: str = "zh-CN-XiaoxiaoNeural"
    edge_voice_en: str = "en-US-AriaNeural"
    edge_rate: str = "+0%"
    edge_pitch: str = "+0Hz"
    tts_base_url: str = "https://api.openai.com/v1"
    tts_api_key: str = field(default="", repr=False)
    tts_model: str = "gpt-4o-mini-tts"
    tts_voice: str = "nova"
    tts_response_format: str = "pcm"
    tts_pcm_sample_rate: int = 24000
    tts_timeout_s: float = 30.0

    robot_name: str = "Companion"
    owner_name: str = "Aubree"            # who the robot nags in the morning
    robot_context_ttl_s: float = 30.0     # live robot snapshot is cached this long
    robot_host: str = ""                 # empty: use the IP of the robot that is talking to us
    robot_port: int = 80
    robot_user: str = "companion"
    robot_web_password: str = field(default="", repr=False)
    robot_bot_timeout_s: float = 25.0
    history_max_messages: int = 16
    session_idle_minutes: int = 30

    max_upload_seconds: int = 20
    min_audio_ms: int = 300
    debug_save_audio: bool = True
    debug_audio_keep: int = 20
    debug_audio_dir: str = str(BACKEND_DIR / "debug_audio")
    turn_timeout_s: float = 38.0   # budget until the first reply audio is ready (ESP32 waits 45 s)
    log_level: str = "INFO"

    def key_status(self) -> dict:
        """Booleans only - never the keys."""
        return {
            "asr": self.asr_provider in ("mock", "local") or bool(self.asr_api_key),
            "llm": self.llm_provider in ("mock", "rules") or bool(self.llm_api_key),
            "tts": self.tts_provider in ("mock", "edge") or bool(self.tts_api_key),
        }

    def problems(self) -> list[str]:
        out = []
        ks = self.key_status()
        if not ks["asr"]:
            out.append("ASR_API_KEY is empty (ASR_PROVIDER=%s)" % self.asr_provider)
        if not ks["llm"]:
            out.append("LLM_API_KEY is empty (LLM_PROVIDER=%s)" % self.llm_provider)
        if not ks["tts"]:
            out.append("TTS_API_KEY is empty (TTS_PROVIDER=%s)" % self.tts_provider)
        if self.asr_provider not in ("openai", "mock", "local"):
            out.append(f"ASR_PROVIDER={self.asr_provider} is not supported (use openai, local or mock)")
        if self.llm_provider not in ("openai", "mock", "rules"):
            out.append(f"LLM_PROVIDER={self.llm_provider} is not supported (use openai, rules or mock)")
        if self.tts_provider not in ("edge", "openai", "mock"):
            out.append(f"TTS_PROVIDER={self.tts_provider} is not supported (use edge, openai or mock)")
        if self.tool_failure_mode not in ("guarded", "canned", "llm"):
            out.append("TOOL_FAILURE_MODE must be guarded, canned or llm")
        return out


def load_settings(env: Optional[Mapping[str, str]] = None, env_file: Optional[Path] = None) -> Settings:
    """Build Settings. With env=None the process environment (plus backend/.env) is used."""
    if env is None:
        load_dotenv(env_file or (BACKEND_DIR / ".env"), override=False)
        env = os.environ
    g = lambda k, d="": env.get(k, d)  # noqa: E731
    shared_key = g("OPENAI_API_KEY")
    shared_url = g("OPENAI_BASE_URL")

    def base(prefix: str, default: str) -> str:
        return (g(prefix + "_BASE_URL") or shared_url or default).rstrip("/")

    d = Settings()
    return Settings(
        host=g("HOST", d.host),
        port=_i(g("PORT"), d.port),
        device_token=g("DEVICE_TOKEN"),
        discovery_enabled=_b(g("DISCOVERY_ENABLED"), d.discovery_enabled),
        discovery_port=_i(g("DISCOVERY_PORT"), d.discovery_port),
        asr_provider=g("ASR_PROVIDER", d.asr_provider).lower(),
        asr_base_url=base("ASR", d.asr_base_url),
        asr_api_key=g("ASR_API_KEY") or shared_key,
        asr_local_model=g("ASR_LOCAL_MODEL", d.asr_local_model),
        asr_model=g("ASR_MODEL", d.asr_model),
        asr_language=g("ASR_LANGUAGE"),
        asr_prompt=g("ASR_PROMPT"),
        asr_timeout_s=_f(g("ASR_TIMEOUT_S"), d.asr_timeout_s),
        llm_provider=g("LLM_PROVIDER", d.llm_provider).lower(),
        llm_base_url=base("LLM", d.llm_base_url),
        llm_api_key=g("LLM_API_KEY") or shared_key,
        llm_model=g("LLM_MODEL", d.llm_model),
        llm_temperature=_f(g("LLM_TEMPERATURE"), d.llm_temperature),
        llm_max_tokens=_i(g("LLM_MAX_TOKENS"), d.llm_max_tokens),
        llm_timeout_s=_f(g("LLM_TIMEOUT_S"), d.llm_timeout_s),
        llm_stream=_b(g("LLM_STREAM"), d.llm_stream),
        enable_tools=_b(g("ENABLE_TOOLS"), d.enable_tools),
        tool_failure_mode=g("TOOL_FAILURE_MODE", d.tool_failure_mode).lower(),
        tts_provider=g("TTS_PROVIDER", d.tts_provider).lower(),
        edge_voice_zh=g("EDGE_VOICE_ZH", d.edge_voice_zh),
        edge_voice_en=g("EDGE_VOICE_EN", d.edge_voice_en),
        edge_rate=g("EDGE_RATE", d.edge_rate),
        edge_pitch=g("EDGE_PITCH", d.edge_pitch),
        tts_base_url=base("TTS", d.tts_base_url),
        tts_api_key=g("TTS_API_KEY") or shared_key,
        tts_model=g("TTS_MODEL", d.tts_model),
        tts_voice=g("TTS_VOICE", d.tts_voice),
        tts_response_format=g("TTS_RESPONSE_FORMAT", d.tts_response_format).lower(),
        tts_pcm_sample_rate=_i(g("TTS_PCM_SAMPLE_RATE"), d.tts_pcm_sample_rate),
        tts_timeout_s=_f(g("TTS_TIMEOUT_S"), d.tts_timeout_s),
        robot_name=g("ROBOT_NAME", d.robot_name),
        owner_name=g("OWNER_NAME", d.owner_name),
        robot_context_ttl_s=_f(g("ROBOT_CONTEXT_TTL_S"), d.robot_context_ttl_s),
        robot_host=g("ROBOT_HOST", d.robot_host),
        robot_port=_i(g("ROBOT_PORT"), d.robot_port),
        robot_user=g("ROBOT_USER", d.robot_user),
        robot_web_password=g("ROBOT_WEB_PASSWORD", ""),
        robot_bot_timeout_s=_f(g("ROBOT_BOT_TIMEOUT_S"), d.robot_bot_timeout_s),
        history_max_messages=_i(g("HISTORY_MAX_MESSAGES"), d.history_max_messages),
        session_idle_minutes=_i(g("SESSION_IDLE_MINUTES"), d.session_idle_minutes),
        max_upload_seconds=_i(g("MAX_UPLOAD_SECONDS"), d.max_upload_seconds),
        min_audio_ms=_i(g("MIN_AUDIO_MS"), d.min_audio_ms),
        debug_save_audio=_b(g("DEBUG_SAVE_AUDIO"), d.debug_save_audio),
        debug_audio_keep=_i(g("DEBUG_AUDIO_KEEP"), d.debug_audio_keep),
        debug_audio_dir=g("DEBUG_AUDIO_DIR", d.debug_audio_dir),
        turn_timeout_s=_f(g("TURN_TIMEOUT_S"), d.turn_timeout_s),
        dialog_file=g("DIALOG_FILE"),
        log_level=g("LOG_LEVEL", d.log_level).upper(),
    )
