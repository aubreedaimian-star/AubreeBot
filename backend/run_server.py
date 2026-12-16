"""Starts the backend with the host/port from .env and prints the addresses the ESP32 can use."""
import socket

import uvicorn

from app.config import load_settings


def lan_ip() -> str:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("10.255.255.255", 1))     # no packet is sent; just selects the outgoing interface
        return s.getsockname()[0]
    except OSError:
        return "127.0.0.1"
    finally:
        s.close()


if __name__ == "__main__":
    cfg = load_settings()
    ip = lan_ip()
    print("=" * 66)
    print(f" Voice companion backend  ->  http://{ip}:{cfg.port}   (health: /health)")
    print(f" ESP32 finds it automatically (UDP {cfg.discovery_port}) or set SERVER_HOST \"{ip}\" in wifi_config.h")
    ks = cfg.key_status()
    print(f" ASR={cfg.asr_provider}({'key ok' if ks['asr'] else 'KEY MISSING'})  "
          f"LLM={cfg.llm_provider}/{cfg.llm_model}({'key ok' if ks['llm'] else 'KEY MISSING'})  "
          f"TTS={cfg.tts_provider}({'ok' if ks['tts'] else 'KEY MISSING'})")
    print(f" Device token: {'required' if cfg.device_token else 'not set'}")
    print("=" * 66)
    uvicorn.run("app.main:app", host=cfg.host, port=cfg.port, log_level="warning")
