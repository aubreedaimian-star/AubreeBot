"""Pretends to be the ESP32 firmware: same raw-socket HTTP/1.1 chunked upload, same response parsing.

Use it to test the backend without any hardware:

    python scripts/esp32_sim.py --wav my_question.wav --out reply.wav
    python scripts/esp32_sim.py --say                 # debug TTS path
    python scripts/esp32_sim.py --discover            # UDP discovery like the firmware
    python scripts/esp32_sim.py --health
"""
from __future__ import annotations

import argparse
import socket
import sys
import time
import wave
from dataclasses import dataclass, field
from pathlib import Path
from urllib.parse import unquote

DISCOVERY_PORT = 48765


@dataclass
class Result:
    status: int = 0
    headers: dict = field(default_factory=dict)
    body: bytes = b""
    chunked: bool = False
    complete: bool = False       # chunked terminator / full content-length seen (stream not truncated)
    first_byte_s: float = 0.0
    total_s: float = 0.0

    @property
    def transcript(self) -> str:
        return unquote(self.headers.get("x-transcript", ""))


class _Reader:
    def __init__(self, sock: socket.socket):
        self.s = sock
        self.buf = b""

    def _fill(self) -> bool:
        d = self.s.recv(65536)
        if not d:
            return False
        self.buf += d
        return True

    def line(self) -> bytes | None:
        while b"\n" not in self.buf:
            if not self._fill():
                return None
        ln, self.buf = self.buf.split(b"\n", 1)
        return ln.rstrip(b"\r")

    def read(self, n: int) -> bytes | None:
        while len(self.buf) < n:
            if not self._fill():
                return None
        out, self.buf = self.buf[:n], self.buf[n:]
        return out

    def rest(self) -> bytes:
        while self._fill():
            pass
        out, self.buf = self.buf, b""
        return out


def _request(host: str, port: int, method: str, path: str, body_chunks=None, token: str = "",
             device_id: str = "esp32s3-sim", timeout: float = 60.0, realtime_s: float = 0.0) -> Result:
    t0 = time.monotonic()
    s = socket.create_connection((host, port), timeout=timeout)
    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    hdr = (f"{method} {path} HTTP/1.1\r\nHost: {host}:{port}\r\nUser-Agent: esp32-sim\r\n"
           f"Accept: application/octet-stream\r\nX-Device-Id: {device_id}\r\nX-Sample-Rate: 16000\r\n"
           "X-Audio-Format: pcm_s16le;channels=1\r\n")
    if token:
        hdr += f"X-Device-Token: {token}\r\n"
    if body_chunks is not None:
        hdr += "Content-Type: application/octet-stream\r\nTransfer-Encoding: chunked\r\n"
    hdr += "Connection: close\r\n\r\n"
    s.sendall(hdr.encode())
    if body_chunks is not None:
        for c in body_chunks:
            s.sendall(f"{len(c):X}\r\n".encode() + c + b"\r\n")
            if realtime_s:
                time.sleep(realtime_s)
        s.sendall(b"0\r\n\r\n")

    r = _Reader(s)
    res = Result()
    status_line = r.line()
    if not status_line or not status_line.startswith(b"HTTP/1."):
        raise ConnectionError(f"bad status line: {status_line!r}")
    res.status = int(status_line.split()[1])
    while True:
        ln = r.line()
        if ln is None:
            raise ConnectionError("closed in headers")
        if ln == b"":
            break
        k, _, v = ln.decode("latin-1").partition(":")
        res.headers[k.strip().lower()] = v.strip()
    res.chunked = "chunked" in res.headers.get("transfer-encoding", "").lower()
    body = bytearray()
    if res.status == 204:
        res.complete = True
    elif res.chunked:
        while True:
            size_line = r.line()
            if size_line is None:
                break                      # truncated stream
            size = int(size_line.split(b";")[0] or b"0", 16)
            if size == 0:
                res.complete = True
                break
            data = r.read(size)
            if data is None:
                break
            if not body:
                res.first_byte_s = time.monotonic() - t0
            body += data
            if r.read(2) is None:
                break
    elif "content-length" in res.headers:
        n = int(res.headers["content-length"])
        data = r.read(n)
        if data is not None:
            body += data
            res.complete = True
    else:
        body += r.rest()
        res.complete = True
    res.body = bytes(body)
    res.total_s = time.monotonic() - t0
    s.close()
    return res


def chat(host: str, port: int, pcm: bytes, *, token: str = "", device_id: str = "esp32s3-sim",
         chunk_ms: int = 100, realtime: bool = False, timeout: float = 60.0) -> Result:
    step = 16000 * 2 * chunk_ms // 1000
    chunks = [pcm[i:i + step] for i in range(0, len(pcm), step)]
    return _request(host, port, "POST", "/api/v1/voice/chat", chunks, token, device_id, timeout,
                    realtime_s=chunk_ms / 1000 if realtime else 0.0)


def get(host: str, port: int, path: str, *, token: str = "", timeout: float = 60.0) -> Result:
    return _request(host, port, "GET", path, None, token, timeout=timeout)


def discover(udp_port: int = DISCOVERY_PORT, timeout: float = 2.0, target: str = "255.255.255.255") -> tuple[str, int] | None:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    s.settimeout(timeout)
    s.sendto(b"VC_DISCOVER_V1", (target, udp_port))
    try:
        data, addr = s.recvfrom(256)
    except socket.timeout:
        return None
    finally:
        s.close()
    if data.startswith(b"VC_HERE_V1 "):
        return addr[0], int(data.split()[1])
    return None


def write_wav(path: str | Path, pcm: bytes, rate: int = 16000) -> None:
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm)


def read_wav16k(path: str | Path) -> bytes:
    with wave.open(str(path), "rb") as w:
        if (w.getframerate(), w.getnchannels(), w.getsampwidth()) != (16000, 1, 2):
            sys.exit("input WAV must be 16 kHz, mono, 16-bit (the firmware format)")
        return w.readframes(w.getnframes())


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=8000)
    ap.add_argument("--token", default="")
    ap.add_argument("--wav", help="16 kHz mono 16-bit WAV to upload as a spoken question")
    ap.add_argument("--out", default="reply.wav", help="where to save the reply audio")
    ap.add_argument("--say", action="store_true", help="GET /api/v1/debug/say (TTS only)")
    ap.add_argument("--discover", action="store_true")
    ap.add_argument("--health", action="store_true")
    a = ap.parse_args()

    if a.discover:
        print("discovered:", discover())
        return
    if a.health:
        r = get(a.host, a.port, "/health", token=a.token)
        print(r.status, r.body.decode())
        return
    if a.say:
        r = get(a.host, a.port, "/api/v1/debug/say", token=a.token)
    elif a.wav:
        r = chat(a.host, a.port, read_wav16k(a.wav), token=a.token)
    else:
        ap.error("give --wav, --say, --discover or --health")
    print(f"HTTP {r.status}  transcript={r.transcript!r}  audio={len(r.body)/32000:.1f}s  "
          f"first_byte={r.first_byte_s:.1f}s total={r.total_s:.1f}s complete={r.complete}")
    if r.status == 200 and r.body:
        write_wav(a.out, r.body)
        print("saved", a.out)
    elif r.body:
        print(r.body.decode(errors="replace"))


if __name__ == "__main__":
    main()
