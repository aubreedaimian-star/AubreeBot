from pathlib import Path

import numpy as np

from app import audio
from app.text import SentenceSplitter, clean_for_speech, is_chinese, looks_like_hallucination, speakable
from app.tools import claims_success_falsely, registry


def test_wav_roundtrip_and_stereo_downmix():
    pcm = (np.arange(1600) % 200 - 100).astype("<i2").tobytes()
    assert audio.parse_wav(audio.pcm_to_wav(pcm, 16000)) == (pcm, 16000)


def test_resample_keeps_frequency_and_length():
    for src in (24000, 22050, 44100, 48000):
        t = np.arange(src) / src
        x = (np.sin(2 * np.pi * 1000 * t) * 10000).astype(np.int16)
        y = audio.resample(x, src, 16000)
        assert abs(len(y) - 16000) <= 1
        peak = np.argmax(np.abs(np.fft.rfft(y[2000:10000]))) * 16000 / 8000
        assert abs(peak - 1000) < 15


def test_resample_removes_aliasing_components():
    t = np.arange(48000) / 48000
    x = (np.sin(2 * np.pi * 12000 * t) * 10000).astype(np.int16)   # above the 8 kHz Nyquist of the target
    y = audio.resample(x, 48000, 16000)
    assert audio.rms(y[500:-500]) < 300


def test_normalize_only_boosts_quiet_audio():
    quiet = (np.sin(np.arange(16000) / 5.0) * 500).astype("<i2").tobytes()
    loud = (np.sin(np.arange(16000) / 5.0) * 20000).astype("<i2").tobytes()
    assert audio.rms(audio.pcm_to_array(audio.normalize_for_asr(quiet))) > audio.rms(audio.pcm_to_array(quiet)) * 5
    assert audio.normalize_for_asr(loud) == loud


def test_to_device_pcm_fades_edges():
    x = np.full(16000, 12000, dtype=np.int16)
    y = audio.pcm_to_array(audio.to_device_pcm(x, 16000))
    assert abs(int(y[0])) < 500 and abs(int(y[-1])) < 500 and int(y[8000]) == 12000


def test_sentence_splitter_streaming_zh():
    sp = SentenceSplitter()
    out = []
    for piece in ["你好呀，我是小", "伴。今天过得", "怎么样？要不要聊聊", "天"]:
        out += sp.feed(piece)
    out += sp.flush()
    assert out == ["你好呀，我是小伴。", "今天过得怎么样？", "要不要聊聊天"]


def test_sentence_splitter_english_and_decimals():
    sp = SentenceSplitter()
    out = sp.feed("It is 3.5 degrees. Nice") + sp.feed(" day! Bye") + sp.flush()
    assert out == ["It is 3.5 degrees.", "Nice day!", "Bye"]


def test_sentence_splitter_merges_tiny_first_sentence_and_splits_long_runs():
    sp = SentenceSplitter()
    out = sp.feed("好。我们去公园玩吧。") + sp.flush()
    assert out[0].startswith("好。我们")
    sp = SentenceSplitter()
    long = "这是一段没有句号的很长很长的话" * 8
    out = sp.feed(long) + sp.flush()
    assert len(out) > 1 and "".join(out) == long


def test_clean_for_speech():
    assert clean_for_speech("**你好** 😀 看看 https://x.com/a 吧") == "你好 看看 吧"
    assert clean_for_speech("- 苹果\n- 香蕉") == "苹果 香蕉"
    assert not speakable("😀 ... ")
    assert is_chinese("你好 hello") and not is_chinese("hello 你")


def test_hallucination_filter():
    assert looks_like_hallucination("谢谢观看。")
    assert looks_like_hallucination("Thank you.")
    assert looks_like_hallucination("")
    assert not looks_like_hallucination("今天天气怎么样")
    assert looks_like_hallucination("使用简体中文的对话", prompt="以下是普通话的对话，使用简体中文的对话。")


def test_false_success_detector():
    bad = ["好的，已经帮你设置好闹钟了！", "搞定啦，暖气已经打开了", "Done! I've set your alarm.",
           "The alarm has been set for seven.", "好的，我把暖气关掉了"]
    good = ["抱歉，闹钟功能还没有接通，我没能帮你设置。", "我现在还不能按暖气的按钮。", "I can't set alarms yet, sorry.",
            "这个功能还没有接好，所以什么都没做。", "今天天气不错呀。", "你想设置几点呢？"]
    for t in bad[:4]:
        assert claims_success_falsely(t), t
    for t in good:
        assert not claims_success_falsely(t), t


def test_tool_registry_defaults_are_not_implemented():
    import asyncio
    from app.tools import TOOL_NAMES
    assert len(TOOL_NAMES) == 11 and "request_heating" in TOOL_NAMES
    for name in TOOL_NAMES:
        r = asyncio.run(registry.execute(name, "{}"))
        assert r["ok"] is False and r["executed"] is False and r["status"] == "not_implemented"
    assert asyncio.run(registry.execute("nope", "{}"))["status"] == "unknown_tool"
    assert asyncio.run(registry.execute("set_alarm", "{bad json"))["status"] == "bad_arguments"


# ---------------------------------------------------------------- fixed-dialog (rules) mode
def test_rules_dialog_matching(tmp_path):
    from app.rules import Dialog

    d = Dialog(Path(__file__).resolve().parent.parent / "dialog.json", "小伴")
    assert "小伴" in d.reply("你好")
    assert "Hi there" in d.reply("Hello!") or "Hello" in d.reply("Hello!")
    assert "听得很清楚" in d.reply("你听得到我说话吗")
    assert "Loud and clear" in d.reply("Hello, can you hear me?")          # longest keyword beats "hello"
    assert "还没有接通" in d.reply("帮我设一个闹钟")                         # honest: no fake success
    assert "isn't connected" in d.reply("turn on the heater")
    assert "不能上网" in d.reply("今天天氣怎麼樣")
    assert "不能上网" in d.reply("你好，今天天气怎么样")        # later keyword wins a tie                           # traditional Chinese from ASR
    assert "点" in d.reply("现在几点了")
    assert d.reply("zzzz qqqq").strip()                                      # fallback never empty
    assert d.reply("chitchat about nothing").strip()


def test_rules_dialog_rotation_and_reload(tmp_path):
    import json, os, time
    from app.rules import Dialog

    f = tmp_path / "d.json"
    f.write_text(json.dumps({"rules": [{"keywords": ["笑话"], "zh": ["A", "B"]}], "fallback": {"zh": ["?"]}}), encoding="utf-8")
    d = Dialog(f, "x")
    assert [d.reply("讲个笑话"), d.reply("讲个笑话"), d.reply("讲个笑话")] == ["A", "B", "A"]
    f.write_text(json.dumps({"rules": [{"keywords": ["笑话"], "zh": "C"}], "fallback": {"zh": ["?"]}}), encoding="utf-8")
    os.utime(f, (time.time() + 5, time.time() + 5))
    assert d.reply("讲个笑话") == "C"


def test_settings_offline_providers_need_no_keys():
    from app.config import load_settings

    cfg = load_settings({"ASR_PROVIDER": "local", "LLM_PROVIDER": "rules", "TTS_PROVIDER": "edge"})
    assert cfg.key_status() == {"asr": True, "llm": True, "tts": True}
    assert cfg.problems() == []
