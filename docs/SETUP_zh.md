# 安装与使用（中文）

ESP32-S3 Zero 桌面陪伴机器人：OLED 表情、语音对话（后端 OpenAI）、温湿度、触摸手势、双 N20 电机、智能闹钟、冬季预热（SwitchBot Bot 按暖气）、手机网页仪表盘。
这是一个**全新工程**；`D:\CE014\V5` 和 `D:\CE014\V6_alarm` 没有被修改。

> 测试状态见 `docs/TEST_REPORT.md`，已知问题见 `docs/KNOWN_ISSUES.md`。

## 目录
```
firmware/CompanionRobot/   Arduino 工程（打开 CompanionRobot.ino）
  pins.h                   唯一的 GPIO 定义
  config.h                 所有可调参数
  secrets.example.h        复制为 secrets.h 后填写（secrets.h 不要提交/分享）
backend/                   FastAPI 后端（ASR gpt-4o-mini-transcribe → gpt-4o-mini + 工具调用 → edge TTS）
tools/compile.bat          一键编译/烧录，日志写到 logs\compile.txt
tools/make_offline_voices.py  生成离线台词 phrases_audio.h（可选）
tests/host/                固件主机单元测试（g++）
docs/                      接线、BLE、Web API、硬件测试、演示、已知问题、测试报告
```

## 1. 固件
1. 复制 `firmware/CompanionRobot/secrets.example.h` 为 `secrets.h`，填：`WIFI_SSID`、`WIFI_PASSWORD`、`WEB_PASSWORD`（≥8 位）、可选 `BACKEND_HOST`（留空=自动发现）、`DEVICE_TOKEN`（与后端一致）、`BOT_MAC`/`BOT_PASSWORD`（可留空，用串口配对）。
2. 库：Adafruit SSD1306、Adafruit GFX（compile.bat 会自动安装）。开发板包 esp32 by Espressif 3.3.x。
3. 运行 `tools\compile.bat`，或 `tools\compile.bat COM5` 编译并烧录。
   Arduino IDE 设置：ESP32S3 Dev Module · USB CDC On Boot: Enabled · Flash Size 4MB · PSRAM Disabled · **Partition Scheme: Huge APP (3MB No OTA)**。
4. 串口监视器 115200，行尾 **Newline**，输入 `help`。

## 2. 后端
```bat
cd backend
python -m venv .venv
.venv\Scripts\pip install -r requirements.txt
copy .env.example .env      REM 或者复制你 V5 后端已有的 .env，再补下面两项
.venv\Scripts\python run_server.py
```
`.env` 需要：`ASR_API_KEY`、`LLM_API_KEY`（OpenAI Key，**只放在这里**，不进固件、不进网页）、`ROBOT_NAME=Companion`、`ROBOT_WEB_PASSWORD`（= 固件 `WEB_PASSWORD`，不填则 GPT 不能控制机器人，会如实说做不到）。
检查：浏览器打开 `http://localhost:8000/health`（只显示 Key 是否配置，不显示 Key）。测试：`.venv\Scripts\pip install -r requirements-dev.txt` 然后 `.venv\Scripts\python -m pytest -q`。

## 3. 串口命令
| 类别 | 命令 |
|---|---|
| 信息 | `help` `status` `diagnostics` `settings` `insight` `wakelog` `i2c scan` `wifi status` |
| 测试 | `mic test` `speaker test` `touch test` `motor test` `r`（录 2 秒） `p`（回放） |
| 电机 | `motor a\|b\|both forward\|reverse` `motor stop` `motor invert a\|b on\|off` `x` / `stop`（急停） `w a s d 0`（旧命令） |
| 表情 | `h` 开心 `z` 睡觉 `t` 提示音 |
| 音量 | `vol 0-85` |
| 闹钟 | `alarm 07:30` `alarmtest` `snooze` `alarmstop` `alarmoff` `time <unix秒>` |
| 暖气 | `heat control on\|off` `heat on\|off`（自动预热） `target 20` `preheat 30` `heater`（状态） |
| SwitchBot | `bot scan` `bot save <MAC>` `bot connect` `bot status` `bot press` `bot disconnect` |
| 语音 | `voice`（开始对话） `voice test` `say <英文句子>` |
| 演示 | `demo full`（完整） `demo`（短，本地） |

## 4. 触摸手势
点一下：开心反应（闹钟响时=贪睡，每次闹钟最多 2 次，之后点也没用；对话中=取消；睡眠时=唤醒）· 连点 3 下：兴奋 · 长按 1 秒：开始语音对话（闹钟响时=停止闹钟）。

## 5. 安全设计摘要
- API Key 只在后端 `.env`；固件、网页、日志都不含 Key。`.gitignore` 排除 `secrets.h`、`.env`。
- 网页：Basic 认证，没有 ≥8 位密码时只读；HTTP 仅限可信局域网。
- 暖气：默认禁止；冷却 10 分钟、每天 3 次；不自动重试；Bot 确认 ≠ 暖气确认（状态永远是 unknown）；GPT 必须先征得确认。
- 电机：单次 ≤1.5 s，序列 ≤6 s，硬件定时器看门狗，换向死区，网页/串口急停。
- GPT 工具失败时，后端会拦截“已经完成”之类的虚假回答。

## 6. 文档
[接线/GPIO](docs/WIRING.md) · [SwitchBot BLE](docs/BLE_SWITCHBOT.md) · [Web API](docs/WEB_API.md) · [硬件测试清单](docs/HARDWARE_TESTS.md) · [演示指南](docs/DEMO_GUIDE.md) · [已知问题](docs/KNOWN_ISSUES.md) · [测试报告](docs/TEST_REPORT.md)
