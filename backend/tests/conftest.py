import socket
import sys
import threading
import time
from pathlib import Path

import numpy as np
import pytest
import uvicorn

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from app.config import load_settings  # noqa: E402
from app.main import create_app  # noqa: E402
from app.tools import registry  # noqa: E402
from tests import fake_upstream  # noqa: E402


def free_port(udp=False) -> int:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM if udp else socket.SOCK_STREAM)
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


class ServerThread:
    def __init__(self, app, port):
        self.server = uvicorn.Server(uvicorn.Config(app, host="127.0.0.1", port=port, log_level="warning", lifespan="on"))
        self.thread = threading.Thread(target=self.server.run, daemon=True)

    def start(self):
        self.thread.start()
        for _ in range(200):
            if self.server.started:
                return
            time.sleep(0.05)
        raise RuntimeError("server did not start")

    def stop(self):
        self.server.should_exit = True
        self.thread.join(timeout=10)


@pytest.fixture(scope="session")
def fake_port():
    port = free_port()
    srv = ServerThread(fake_upstream.make_app(), port)
    srv.start()
    yield port
    srv.stop()


@pytest.fixture(autouse=True)
def _reset(fake_port):
    fake_upstream.STATE.reset()
    registry.unregister_all()
    yield


@pytest.fixture
def backend(fake_port, tmp_path):
    started = []

    def make(**env):
        base = f"http://127.0.0.1:{fake_port}/v1"
        port = free_port()
        e = {
            "ASR_BASE_URL": base, "LLM_BASE_URL": base, "TTS_BASE_URL": base,
            "ASR_API_KEY": fake_upstream.GOOD_KEY, "LLM_API_KEY": fake_upstream.GOOD_KEY,
            "TTS_API_KEY": fake_upstream.GOOD_KEY, "TTS_PROVIDER": "openai", "TTS_RESPONSE_FORMAT": "pcm",
            "DISCOVERY_ENABLED": "false", "DEBUG_AUDIO_DIR": str(tmp_path / "dbg"), "PORT": str(port),
            "LOG_LEVEL": "WARNING",
        }
        e.update({k: str(v) for k, v in env.items()})
        cfg = load_settings(env=e)
        srv = ServerThread(create_app(cfg), port)
        srv.start()
        started.append(srv)
        return port, cfg

    yield make
    for s in started:
        s.stop()


def speech_pcm(seconds=1.5, amp=5000, freq=300.0) -> bytes:
    """Loud, speech-like test signal (amplitude modulated tone) at 16 kHz."""
    n = int(16000 * seconds)
    t = np.arange(n) / 16000
    env = 0.5 * (1 + np.sin(2 * np.pi * 3 * t))
    return (np.sin(2 * np.pi * freq * t) * env * amp).astype("<i2").tobytes()
