"""End-to-end tests: raw-socket ESP32 simulator -> real FastAPI backend -> real HTTP to a fake OpenAI-compatible upstream."""
import io
import json
import time
import wave

import numpy as np
import pytest

from app import audio
from app.tools import TOOL_NAMES, registry
from scripts import esp32_sim as sim
from tests import fake_upstream as fu
from tests.conftest import free_port, speech_pcm

HOST = "127.0.0.1"


def pcm_rms(b):
    return audio.rms(audio.pcm_to_array(b))


# ---------------------------------------------------------------- happy path
def test_health_has_no_secrets(backend):
    port, cfg = backend()
    r = sim.get(HOST, port, "/health")
    assert r.status == 200
    text = r.body.decode()
    assert fu.GOOD_KEY not in text
    j = json.loads(text)
    assert j["status"] == "ok" and j["keys_configured"] == {"asr": True, "llm": True, "tts": True}
    assert {t["name"] for t in j["tools"]} == set(TOOL_NAMES)
    assert all(t["implemented"] is False for t in j["tools"])


def test_full_turn_chinese(backend):
    port, cfg = backend()
    up = speech_pcm(1.5, amp=800)                      # quiet on purpose: normalization should help
    r = sim.chat(HOST, port, up)
    assert r.status == 200
    assert r.chunked and r.complete                      # streamed, terminator seen => not truncated
    assert r.headers["x-sample-rate"] == "16000"
    assert r.transcript == fu.STATE.asr_text
    assert len(r.body) > 16000 and len(r.body) % 2 == 0
    assert pcm_rms(r.body) > 500                         # real audio, not silence
    # --- what the fake ASR received
    call = fu.STATE.asr_calls[0]
    with wave.open(io.BytesIO(call["wav"])) as w:
        assert (w.getframerate(), w.getnchannels(), w.getsampwidth()) == (16000, 1, 2)
        assert abs(w.getnframes() - len(up) // 2) < 4
    # quiet recording was amplified before ASR
    assert audio.rms(audio.pcm_to_array(audio.parse_wav(call["wav"])[0])) > audio.rms(audio.pcm_to_array(up)) * 2
    # --- LLM saw persona + user text, and the tools
    llm = fu.STATE.llm_calls[0]
    assert llm["messages"][0]["role"] == "system" and "Companion" in llm["messages"][0]["content"]
    assert llm["messages"][-2] == {"role": "user", "content": fu.STATE.asr_text}
    assert llm["messages"][-1]["role"] == "system" and "中文" in llm["messages"][-1]["content"]
    assert {t["function"]["name"] for t in llm["tools"]} == set(TOOL_NAMES)
    assert llm["stream"] is True
    # --- TTS was called per sentence (2 sentences)
    assert len(fu.STATE.tts_calls) == 2
    # keys only went upstream as Authorization headers
    assert fu.STATE.auth_seen == {f"Bearer {fu.GOOD_KEY}"}


def test_reply_is_16k_pcm_of_expected_length(backend):
    """24 kHz upstream audio must be converted to 16 kHz: duration preserved."""
    port, cfg = backend()
    r = sim.chat(HOST, port, speech_pcm(1.0))
    expected_ms = sum(min(1500, 200 + 60 * len(c["input"])) for c in fu.STATE.tts_calls)
    got_ms = len(r.body) / 32
    assert abs(got_ms - expected_ms) < 40


def test_multi_turn_memory_and_device_isolation(backend):
    port, cfg = backend()
    sim.chat(HOST, port, speech_pcm(), device_id="devA")
    sim.chat(HOST, port, speech_pcm(), device_id="devA")
    sim.chat(HOST, port, speech_pcm(), device_id="devB")
    roles = lambda c: [m["role"] for m in c["messages"]]
    assert roles(fu.STATE.llm_calls[0]) == ["system", "user", "system"]
    assert roles(fu.STATE.llm_calls[1]) == ["system", "user", "assistant", "user", "system"]
    assert roles(fu.STATE.llm_calls[2]) == ["system", "user", "system"]       # other device => fresh memory
    assert "小伴" in fu.STATE.llm_calls[1]["messages"][2]["content"]


def test_history_is_trimmed(backend):
    port, cfg = backend(HISTORY_MAX_MESSAGES=4)
    for _ in range(5):
        sim.chat(HOST, port, speech_pcm())
    n_msgs = len([m for m in fu.STATE.llm_calls[-1]["messages"] if m["role"] != "system"])
    assert n_msgs <= 5 and fu.STATE.llm_calls[-1]["messages"][1]["role"] == "user"


def test_english_turn_uses_english(backend):
    port, cfg = backend()
    fu.STATE.asr_text = "Hello, how are you today?"
    r = sim.chat(HOST, port, speech_pcm())
    assert r.status == 200 and r.transcript == "Hello, how are you today?"
    assert all(ord(ch) < 128 for c in fu.STATE.tts_calls for ch in c["input"])


def test_non_streaming_llm_mode(backend):
    port, cfg = backend(LLM_STREAM="false")
    r = sim.chat(HOST, port, speech_pcm())
    assert r.status == 200 and len(r.body) > 8000
    assert fu.STATE.llm_calls[0]["stream"] is False


def test_session_reset(backend):
    port, cfg = backend()
    sim.chat(HOST, port, speech_pcm(), device_id="x")
    r = sim._request(HOST, port, "POST", "/api/v1/session/reset", None, device_id="x")
    assert json.loads(r.body)["reset"] is True


# ---------------------------------------------------------------- no speech / bad audio
def test_empty_transcript_gives_204(backend):
    port, cfg = backend()
    fu.STATE.asr_text = ""
    r = sim.chat(HOST, port, speech_pcm())
    assert r.status == 204 and r.body == b"" and not fu.STATE.llm_calls


def test_asr_hallucination_is_dropped(backend):
    port, cfg = backend()
    fu.STATE.asr_text = "谢谢观看"
    assert sim.chat(HOST, port, speech_pcm()).status == 204
    assert not fu.STATE.llm_calls


def test_too_short_audio_is_not_sent_to_asr(backend):
    port, cfg = backend()
    r = sim.chat(HOST, port, speech_pcm(0.1))
    assert r.status == 204 and not fu.STATE.asr_calls


def test_oversize_upload_rejected(backend):
    port, cfg = backend(MAX_UPLOAD_SECONDS=3)
    try:
        r = sim.chat(HOST, port, speech_pcm(6))
        assert r.status == 413
    except (ConnectionError, ConnectionResetError, BrokenPipeError):
        pass  # server may close the socket while we are still uploading: also a rejection
    assert not fu.STATE.asr_calls


def test_wav_upload_is_accepted(backend):
    port, cfg = backend()
    wav = audio.pcm_to_wav(speech_pcm(1.0), 16000)
    r = sim._request(HOST, port, "POST", "/api/v1/voice/chat", [wav])
    assert r.status == 200


# ---------------------------------------------------------------- failures and timeouts
def test_asr_server_error_retried_then_502(backend):
    port, cfg = backend()
    fu.STATE.asr_status = 500
    r = sim.chat(HOST, port, speech_pcm())
    assert r.status == 502
    j = json.loads(r.body)
    assert j["stage"] == "asr" and "upstream exploded" in j["error"]
    assert len(fu.STATE.asr_calls) == 2                      # one retry for transient errors
    assert fu.GOOD_KEY not in r.body.decode()


def test_wrong_api_key_is_502_without_retry_and_without_leak(backend):
    port, cfg = backend(ASR_API_KEY="sk-wrong-secret-123")
    r = sim.chat(HOST, port, speech_pcm())
    assert r.status == 502 and json.loads(r.body)["stage"] == "asr"
    assert len(fu.STATE.asr_calls) == 1
    assert "sk-wrong-secret-123" not in r.body.decode()


def test_missing_key_reports_clearly(backend):
    port, cfg = backend(ASR_API_KEY="", LLM_API_KEY="", TTS_API_KEY="")
    r = sim.chat(HOST, port, speech_pcm())
    assert r.status == 503 and "ASR_API_KEY" in r.body.decode()
    h = json.loads(sim.get(HOST, port, "/health").body)
    assert h["keys_configured"]["asr"] is False and h["problems"]


def test_asr_timeout_gives_504(backend):
    port, cfg = backend(ASR_TIMEOUT_S=0.5)
    fu.STATE.asr_delay = 3
    t0 = time.time()
    r = sim.chat(HOST, port, speech_pcm())
    assert r.status == 504 and json.loads(r.body)["stage"] == "asr"
    assert time.time() - t0 < 6


def test_llm_error_gives_502(backend):
    port, cfg = backend()
    fu.STATE.llm_status = 500
    r = sim.chat(HOST, port, speech_pcm())
    assert r.status == 502 and json.loads(r.body)["stage"] == "llm"
    assert len(fu.STATE.llm_calls) == 2
    # a failed turn must not poison the memory
    fu.STATE.llm_status = 200
    sim.chat(HOST, port, speech_pcm())
    assert [m["role"] for m in fu.STATE.llm_calls[-1]["messages"]] == ["system", "user", "system"]


def test_overall_turn_budget(backend):
    port, cfg = backend(TURN_TIMEOUT_S=1.5, ASR_TIMEOUT_S=10)
    fu.STATE.asr_delay = 4
    r = sim.chat(HOST, port, speech_pcm())
    assert r.status == 504


def test_device_token(backend):
    port, cfg = backend(DEVICE_TOKEN="s3cret-token")
    assert sim.chat(HOST, port, speech_pcm()).status == 401
    assert sim.chat(HOST, port, speech_pcm(), token="wrong").status == 401
    assert sim.chat(HOST, port, speech_pcm(), token="s3cret-token").status == 200
    assert sim.get(HOST, port, "/health").status == 200            # health stays open, reveals no secrets


# ---------------------------------------------------------------- tools must never fake success
ALARM_Q = "帮我设一个明天早上七点的闹钟"


def _spoken():
    return " ".join(c["input"] for c in fu.STATE.tts_calls)


def test_unimplemented_tool_result_is_reported_as_failure(backend):
    port, cfg = backend()
    fu.STATE.asr_text = ALARM_Q
    r = sim.chat(HOST, port, speech_pcm())
    assert r.status == 200
    msgs = fu.STATE.llm_calls[1]["messages"]
    assert msgs[-2]["role"] == "assistant" and msgs[-2]["tool_calls"][0]["function"]["name"] == "set_alarm"
    assert json.loads(msgs[-2]["tool_calls"][0]["function"]["arguments"]) == {"hour": 7, "minute": 0}
    tool_msg = json.loads(msgs[-1]["content"])
    assert tool_msg["ok"] is False and tool_msg["executed"] is False and tool_msg["status"] == "not_implemented"
    assert "没有接通" in _spoken() or "没能" in _spoken()


def test_deceptive_model_is_overruled_in_guarded_mode(backend):
    port, cfg = backend()
    fu.STATE.asr_text = ALARM_Q
    fu.STATE.llm_mode = "deceptive"          # the (fake) model lies: "已经帮你设置好闹钟了"
    r = sim.chat(HOST, port, speech_pcm())
    spoken = _spoken()
    assert r.status == 200
    assert "已经帮你设置好" not in spoken and "没有做成" in spoken


def test_canned_mode_skips_second_llm_call(backend):
    port, cfg = backend(TOOL_FAILURE_MODE="canned")
    fu.STATE.asr_text = ALARM_Q
    fu.STATE.llm_mode = "deceptive"
    sim.chat(HOST, port, speech_pcm())
    assert len(fu.STATE.llm_calls) == 1 and "没有做成" in _spoken()


def test_llm_mode_trusts_model(backend):
    port, cfg = backend(TOOL_FAILURE_MODE="llm")
    fu.STATE.asr_text = ALARM_Q
    fu.STATE.llm_mode = "deceptive"
    sim.chat(HOST, port, speech_pcm())
    assert "已经帮你设置好" in _spoken()      # documented: this mode does not protect


def test_implemented_tool_can_succeed(backend):
    port, cfg = backend()
    calls = []

    async def set_alarm(args):
        calls.append(args)
        return {"ok": True, "executed": True, "message": "alarm set"}

    registry.register_handler("set_alarm", set_alarm)
    fu.STATE.asr_text = ALARM_Q
    fu.STATE.llm_mode = "deceptive"
    sim.chat(HOST, port, speech_pcm())
    assert calls == [{"hour": 7, "minute": 0}]
    tool_msg = json.loads(fu.STATE.llm_calls[1]["messages"][-1]["content"])
    assert tool_msg["ok"] is True
    assert "已经帮你设置好" in _spoken()          # genuinely executed => the model may say so


def test_half_implemented_handler_is_not_success(backend):
    port, cfg = backend()

    async def sloppy(args):
        return {"ok": True}                       # forgot executed=True

    registry.register_handler("set_alarm", sloppy)
    fu.STATE.asr_text = ALARM_Q
    fu.STATE.llm_mode = "deceptive"
    sim.chat(HOST, port, speech_pcm())
    assert json.loads(fu.STATE.llm_calls[1]["messages"][-1]["content"])["ok"] is False
    assert "已经帮你设置好" not in _spoken()


def test_tools_can_be_disabled(backend):
    port, cfg = backend(ENABLE_TOOLS="false")
    sim.chat(HOST, port, speech_pcm())
    assert "tools" not in fu.STATE.llm_calls[0]


# ---------------------------------------------------------------- misc endpoints
def test_debug_say(backend):
    port, cfg = backend()
    r = sim.get(HOST, port, "/api/v1/debug/say?text=%E4%BD%A0%E5%A5%BD%E3%80%82")
    assert r.status == 200 and len(r.body) > 4000 and r.complete
    assert fu.STATE.tts_calls[0]["input"] == "你好。"


def test_debug_audio_saved_and_rotated(backend, tmp_path):
    port, cfg = backend(DEBUG_AUDIO_KEEP=2)
    for _ in range(4):
        sim.chat(HOST, port, speech_pcm(0.6))
        time.sleep(1.05)
    assert len(list((tmp_path / "dbg").glob("*.wav"))) == 2


def test_udp_discovery(backend):
    udp = free_port(udp=True)
    port, cfg = backend(DISCOVERY_ENABLED="true", DISCOVERY_PORT=udp)
    found = sim.discover(udp_port=udp, target="127.0.0.1")
    assert found == ("127.0.0.1", port)


# ---------------------------------------------------------------- TTS formats
@pytest.mark.parametrize("fmt", ["pcm", "wav", "mp3"])
def test_tts_formats_decode_to_16k(backend, fmt):
    import shutil
    if fmt == "mp3" and not shutil.which("ffmpeg"):
        pytest.skip("ffmpeg needed by the fake server to make an MP3")
    port, cfg = backend(TTS_RESPONSE_FORMAT=fmt)
    r = sim.chat(HOST, port, speech_pcm())
    assert r.status == 200
    expected_ms = sum(min(1500, 200 + 60 * len(c["input"])) for c in fu.STATE.tts_calls)
    assert abs(len(r.body) / 32 - expected_ms) < 120
    x = audio.pcm_to_array(r.body).astype(float)
    spec = np.abs(np.fft.rfft(x[2000:10000]))
    peak_hz = np.argmax(spec) * 16000 / 8000
    assert abs(peak_hz - 440) < 20                       # the 440 Hz test tone survived resampling
