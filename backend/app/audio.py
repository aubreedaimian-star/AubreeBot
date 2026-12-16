"""PCM / WAV helpers. Everything the ESP32 sends or plays is 16 kHz, mono, signed 16-bit little endian."""
from __future__ import annotations

import io
import math
import wave

import numpy as np

from .config import TARGET_RATE


def pcm_to_array(pcm: bytes) -> np.ndarray:
    if len(pcm) % 2:
        pcm = pcm[:-1]
    return np.frombuffer(pcm, dtype="<i2")


def array_to_pcm(x: np.ndarray) -> bytes:
    return np.clip(x, -32768, 32767).astype("<i2").tobytes()


def pcm_to_wav(pcm: bytes, rate: int = TARGET_RATE) -> bytes:
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm)
    return buf.getvalue()


def parse_wav(data: bytes) -> tuple[bytes, int]:
    """Return (mono s16le pcm, sample_rate) from a PCM WAV file. Multi-channel is averaged."""
    with wave.open(io.BytesIO(data), "rb") as w:
        ch, width, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if width == 1:
        x = (np.frombuffer(raw, dtype=np.uint8).astype(np.int16) - 128) << 8
    elif width == 2:
        x = np.frombuffer(raw, dtype="<i2")
    elif width == 4:
        x = (np.frombuffer(raw, dtype="<i4") >> 16).astype(np.int16)
    else:
        raise ValueError(f"unsupported WAV sample width {width}")
    if ch > 1:
        x = x[: len(x) // ch * ch].reshape(-1, ch).astype(np.int32).mean(axis=1).astype(np.int16)
    return x.astype("<i2").tobytes(), rate


def duration_ms(pcm: bytes, rate: int = TARGET_RATE) -> int:
    return int(len(pcm) // 2 * 1000 / rate)


def rms(x: np.ndarray) -> float:
    if x.size == 0:
        return 0.0
    return float(np.sqrt(np.mean(x.astype(np.float64) ** 2)))


def dbfs(value: float) -> float:
    return 20 * math.log10(max(value, 1e-9) / 32768.0)


def normalize_for_asr(pcm: bytes, target_peak: float = 0.8, max_gain: float = 8.0) -> bytes:
    """Bring quiet ADC recordings up to a level the ASR handles well. Loud audio is left untouched."""
    x = pcm_to_array(pcm).astype(np.float32)
    if x.size == 0:
        return pcm
    peak = float(np.max(np.abs(x)))
    if peak < 1.0:
        return pcm
    # use a robust peak so a single click does not stop us from amplifying speech
    robust = float(np.percentile(np.abs(x), 99.5)) or peak
    gain = min(max_gain, target_peak * 32767.0 / max(robust, 1.0))
    if gain <= 1.5:      # already loud enough, leave the recording untouched
        return pcm
    return array_to_pcm(x * gain)


def _lowpass_kernel(cutoff_norm: float, taps: int = 121) -> np.ndarray:
    """Windowed-sinc low-pass. cutoff_norm is relative to the sample rate (0..0.5)."""
    n = np.arange(taps) - (taps - 1) / 2
    h = np.sinc(2 * cutoff_norm * n) * 2 * cutoff_norm
    h *= np.kaiser(taps, 8.0)
    return (h / h.sum()).astype(np.float32)


def resample(x: np.ndarray, src: int, dst: int) -> np.ndarray:
    """High-quality-enough speech resampler: FIR anti-alias filter + linear interpolation."""
    if src == dst or x.size == 0:
        return x
    xf = x.astype(np.float32)
    if dst < src:
        xf = np.convolve(xf, _lowpass_kernel(0.46 * dst / src), mode="same")
    n_out = int(round(len(xf) * dst / src))
    t = np.arange(n_out, dtype=np.float64) * src / dst
    out = np.interp(t, np.arange(len(xf), dtype=np.float64), xf)
    return np.clip(out, -32768, 32767).astype(np.int16)


def to_device_pcm(samples: np.ndarray, src_rate: int, fade_ms: int = 4, peak_target: float = 0.9) -> bytes:
    """Resample to 16 kHz, apply tiny fades (no clicks between sentences) and gentle peak limiting."""
    y = resample(samples, src_rate, TARGET_RATE).astype(np.float32)
    if y.size == 0:
        return b""
    peak = float(np.max(np.abs(y)))
    if peak > peak_target * 32767:
        y *= peak_target * 32767 / peak
    f = min(int(TARGET_RATE * fade_ms / 1000), y.size // 2)
    if f > 0:
        ramp = np.linspace(0.0, 1.0, f, dtype=np.float32)
        y[:f] *= ramp
        y[-f:] *= ramp[::-1]
    return array_to_pcm(y)


def decode_mp3(data: bytes) -> tuple[np.ndarray, int]:
    """Decode MP3 to mono int16 using miniaudio (no ffmpeg needed)."""
    import miniaudio

    snd = miniaudio.mp3_read_s16(data)
    x = np.frombuffer(snd.samples, dtype=np.int16)
    if snd.nchannels > 1:
        x = x[: len(x) // snd.nchannels * snd.nchannels].reshape(-1, snd.nchannels).astype(np.int32).mean(axis=1).astype(np.int16)
    return x, snd.sample_rate


def tone_pcm(freq: float, ms: int, amp: float = 0.3, rate: int = TARGET_RATE) -> bytes:
    n = int(rate * ms / 1000)
    t = np.arange(n) / rate
    return array_to_pcm(np.sin(2 * np.pi * freq * t) * amp * 32767)
