"""python -m app.check_config : prints what is configured (never prints keys)."""
from .config import load_settings

cfg = load_settings()
ks = cfg.key_status()
print(f"ASR : {cfg.asr_provider:6} model={cfg.asr_model:18} key={'set' if ks['asr'] else 'MISSING'}")
print(f"LLM : {cfg.llm_provider:6} model={cfg.llm_model:18} key={'set' if ks['llm'] else 'MISSING'}")
print(f"TTS : {cfg.tts_provider:6} key={'set' if ks['tts'] else 'MISSING'}")
print(f"Device token: {'set' if cfg.device_token else 'not set (anyone on your LAN can use the backend)'}")
problems = cfg.problems()
for p in problems:
    print("PROBLEM:", p)
raise SystemExit(1 if problems else 0)
