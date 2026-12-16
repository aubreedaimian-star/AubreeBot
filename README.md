# Companion

**A desk robot that gets you out of a cold bed — and checks that the heater actually came on.**

ESP32-S3 · one temperature/humidity sensor · a SwitchBot finger · a very rude alarm.
UCL CASA0014 Connected Environments project by Aubree Dai.

---

## The problem: two reasons I can't get up

**1. The room is freezing.** My heater has a timer that runs for two hours at most. Set it at
midnight and it is off long before my alarm. I wake up in a cold room, so I stay under the duvet.

**2. The alarm is too easy to kill.** A phone alarm is one thumb away. Swipe, snooze, swipe,
it's 10 a.m.

Two different problems — environment and behaviour — that both end the same way: still in bed.

## The idea: fix the room, then fix the human

Companion sits on the desk and does two jobs that normally need two gadgets:

| | Before | With Companion |
|---|---|---|
| Room at alarm time | heater's 2 h timer ran out hours ago | robot presses the heater button *before* the alarm, then **checks the room really warmed up** |
| Alarm | swipe to dismiss | max **2 snoozes**, each round louder and ruder, then it refuses: *"Nope. No more snoozes. Get up, Aubree!"* |
| Knowing if it worked | you don't | **wake-up log**: minutes to get up, snoozes, room temperature at ring and at get-up, last 7 mornings |

## What makes it different: closing the loop with one sensor

A SwitchBot Bot can only say *"I pressed the button."* It cannot know whether the heater is on —
the same press could switch it **off**. Most smart-home setups stop there and report "heating on".

Companion doesn't trust the press. After every press it watches the room with its SHT3X sensor:

```
press ─▶ watching ─▶ +0.5 °C within 30 min ─▶ CONFIRMED  "Room's warming up. You're welcome."
                  ├▶ no rise                 ─▶ NO_RISE    "I think the heater is off. Go check, Aubree."
                  └▶ room got colder         ─▶ FELL       (the press probably switched it off)
CONFIRMED ─▶ room turns down from its peak after ≥1 h ─▶ TIMER ENDED  "The heater just gave up. Two hours, as usual."
```

That turns a blind actuator into a **closed control loop** using only sensors already on the robot.
Every verdict is labelled *inferred from room temperature* — on the screen, in the API and in what
the AI is allowed to say.

The same data drives the rest of its environmental awareness:

- **Comfort classes** relative to *your* target temperature (cold / chilly / comfy / warm / hot) with
  hysteresis, a 0–100 comfort score, and humidity classes (dry / ok / damp).
- **Trend**: least-squares slope over the last 30 minutes, in °C per hour.
- **It offers, never decides.** When it's cold and you're around it asks *"It's freezing. Double-tap me
  and I'll turn the heater on."* A double-tap is the yes. Unattended heating stays off by default.

## Personality: Tamagotchi × Aibo, with attitude

- **Aibo**: a body and a face — OLED expressions, small N20 motor gestures (shiver when cold, shake when
  the alarm rings), touch gestures, real voice conversation.
- **Tamagotchi**: a **bond meter** that grows when you pet it or talk to it and slowly decays when
  you ignore it. Neglect it and it greets you with *"Oh, so you do remember me."*
- **Voice**: 23 short offline lines for the moments that matter (alarm, heater verdicts, comfort),
  plus full conversation through a backend (OpenAI speech-to-text → GPT-4o-mini with tool calls →
  TTS). The AI sees a live snapshot of the room, the alarm and the heater check, and can only act
  through tools that report honestly whether something really happened.

## The pet app

Open `http://<robot-ip>/pet` on a phone and add it to the home screen: a cosy pixel-art pet screen —
the robot's mood and friendship hearts, the room now and over 24 h, a week of mornings (minutes to get
up, snoozes), and three big buttons (Pet, Alarm, Heater). Served by the robot itself, no cloud, no install.
Sprites and palette live in [`docs/art/pet_art.json`](docs/art/pet_art.json) so a native Flutter app can
draw the same character.

## How it works

```mermaid
flowchart LR
  subgraph Robot [ESP32-S3 Zero]
    S[SHT3X temp/RH] --> I[insight: comfort, trend,<br/>heater closed loop, bond]
    T[touch] --> R[state machine]
    I --> R
    A[alarm + preheat<br/>UK time, NVS guards] --> R
    R --> O[OLED face] & SP[speaker] & M[N20 motors]
    R --> W[wake-up log]
    R --> B[BLE worker]
  end
  B -- press 57 01 00 --> SB[SwitchBot Bot] -- presses --> H[heater timer]
  H -. warms .-> S
  R <-- Wi-Fi --> BE[FastAPI backend<br/>ASR → LLM + tools → TTS]
  BE -- REST + Basic auth --> R
  P[phone dashboard] -- REST --> R
```

Hardware: ESP32-S3 Zero, SSD1306 OLED, SHT3X, INMP441 mic, MAX98357A amp + speaker, HW-139
touch pad, 2 × N20 motors with driver, SwitchBot Bot. Wiring in [`docs/WIRING.md`](docs/WIRING.md).

## Safety by design

- Heating is **off by default**; every press goes through one policy gate (master switch, 10 min
  cooldown, 3 presses/day, no automatic retry — a repeated press could change the heater's timer).
- Motors: ≤1.5 s per move, hardware-timer watchdog, emergency stop on web and serial. No autonomous
  driving: there are no cliff or obstacle sensors.
- Secrets: API keys live only in the backend `.env`; Wi-Fi and web passwords only in `secrets.h`;
  both are git-ignored. Dashboard uses HTTP Basic auth and is meant for a trusted LAN only.

## Status — honest

| Part | State |
|---|---|
| Firmware compiles for ESP32-S3 (Arduino core 3.3.12) | ✅ real build: 1.40 MB flash (44 %), 80 KB RAM, 0 errors |
| Host unit tests (firmware logic) | ✅ 102 + 30 alarm state-machine tests |
| Backend tests | ✅ 62 |
| Speaker, touch, alarm snooze counting | ✅ seen on hardware |
| Heater closed loop, comfort lines, wake-up log, bond | ⏳ new — needs a hardware run ([`docs/HARDWARE_TESTS.md`](docs/HARDWARE_TESTS.md)) |
| SwitchBot press on the real heater, full voice conversation | ⏳ needs a hardware run |

## Repository

```
firmware/CompanionRobot/   Arduino sketch (open CompanionRobot.ino)
backend/                   FastAPI voice backend
tools/                     compile.bat, make_offline_voices.py
tests/host/                g++ unit tests for the firmware logic
docs/                      setup (中文), wiring, API, hardware tests, product story
```

Setup: [`docs/SETUP_zh.md`](docs/SETUP_zh.md) · API: [`docs/WEB_API.md`](docs/WEB_API.md) ·
Story: [`docs/PRODUCT_STORY.md`](docs/PRODUCT_STORY.md)

## Credits

SwitchBot BLE protocol from [OpenWonderLabs/SwitchBotAPI-BLE](https://github.com/OpenWonderLabs/SwitchBotAPI-BLE).
Built with Arduino-ESP32, Adafruit SSD1306/GFX, FastAPI.
