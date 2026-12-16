# Aubree

**A desk robot that senses a cold room, asks before heating it, and checks that the heater really came on.**

ESP32-S3 · two thermometers (SHT3X in the robot, DHT22 at the heater node) · a Wi-Fi servo that presses the heater button · a very rude alarm.
UCL CASA0016 *Making, Designing and Building Connected Sensor Systems* (DIY Environmental Monitoring), by Aubree Dai, MSc Connected Environments.

<p align="center">
  <img src="images/robot_oled_front.jpg" width="31%" alt="The robot's OLED face and ESP32-S3 board">
  <img src="images/heater_node_enclosure.jpg" width="31%" alt="Heater node enclosure with servo and DHT22">
  <img src="images/web_heating_tab.jpg" width="31%" alt="Web app heating tab">
</p>

---

## The problem: two reasons I can't get up

**1. The room is freezing.** My heater has a timer that runs for two hours at most. Set it at
midnight and it is off long before my alarm. I wake up in a cold room, so I stay under the duvet.

**2. The alarm is too easy to kill.** A phone alarm is one thumb away. Swipe, snooze, swipe,
it's 10 a.m.

Two different problems, environment and behaviour, that both end the same way: still in bed.

## The idea: sense the room, then act, then check

| | Before | With Aubree |
|---|---|---|
| Room at alarm time | heater's 2 h timer ran out hours ago | robot asks, I double-tap, a servo presses the heater button, then it **checks the room really warmed up** |
| Alarm | swipe to dismiss | max **2 snoozes**, each round louder and ruder, then it refuses: *"Nope. No more snoozes. Get up, Aubree!"* |
| Knowing if it worked | you don't | **wake-up log**: minutes to get up, snoozes, room temperature at ring and at get-up, last 7 mornings |

## Sensing the environment

| Sensor | Where | What it gives |
|---|---|---|
| SHT3X (±0.2 °C datasheet) | inside the robot | room temperature and humidity, kept in a 60 s history |
| DHT22 (±0.5 °C datasheet) | at the heater node | a second reading from a second place, used for the heater check |
| INMP441 microphone | robot | voice conversation |
| HW-139 touch pad | robot | pet, wake, double-tap = consent |

**Two sensors, two places.** The SHT3X sits next to a warm ESP32, so it reads high. Room temperature is the SHT3X reading plus a user-set offset (−5 to +5 °C, Settings in the web app). Humidity is not corrected. The DHT22 sits at the heater side and is shown separately in the web app and history chart.

**Comfort and trend.** Comfort (cold / chilly / comfy / warm / hot) is judged against *your* target temperature with hysteresis, plus a 0 to 100 comfort score and humidity classes (dry / ok / damp). Trend is the least-squares slope over the last 30 minutes, in °C per hour.

## What makes it different: closing the loop with one thermometer

A SwitchBot Bot can only say *"I pressed the button."* It cannot know whether the heater is on, and the same press could switch it **off**. Most smart-home setups stop there and report "heating on".

Aubree doesn't trust the press. After every press it watches the room:

```
press ─▶ watching ─▶ +0.5 °C within 30 min ─▶ CONFIRMED  "Room's warming up. You're welcome."
                  ├▶ no rise                 ─▶ NO_RISE    "I think the heater is off. Go check, Aubree."
                  └▶ room got colder         ─▶ FELL       (the press probably switched it off)
CONFIRMED ─▶ room turns down from its peak after ≥1 h ─▶ TIMER ENDED  "The heater just gave up. Two hours, as usual."
```

The heater node applies the same rule to its own DHT22 (thresholds in `firmware/HeaterNode/node_config.h`), and a missing reading is reported as `no_data`, never guessed. That turns a blind actuator into a **closed control loop**. Every verdict is labelled *inferred from room temperature* on screen, in the API and in what the AI is allowed to say.

## It offers, never decides

When the room is below your target by a margin you set in the web app, and you are around, the robot asks out loud: *"It's freezing. Double-tap me and I'll turn the heater on."* Two taps on the touch pad within 20 seconds are the yes. It asks at most about once every 90 minutes, only between 07:00 and 22:00, and unattended heating stays **off by default**.

Serial command `ask heat` makes it ask now, for testing; it prints why it will not ask (asleep, cooldown, heater node refuses, heating control off).

## Personality: Tamagotchi × Aibo, with attitude

- **Aibo**: a body and a face. OLED expressions, small N20 motor gestures (shiver when cold, shuffle forward and back while the alarm rings), touch gestures, real voice conversation.
- **Tamagotchi**: a **bond meter** that grows when you pet it or talk to it and slowly decays when you ignore it. Neglect it and it greets you with *"Oh, so you do remember me."*
- **Voice**: 23 short offline lines for the moments that matter (alarm, heater verdicts, comfort), plus full conversation through a backend (speech-to-text, then an LLM with tool calls, then TTS). The AI sees a live snapshot of the room, the alarm and the heater check, and can only act through tools that report honestly whether something really happened.

## Web app and pet page

- `web/` is the Aubree web app (React, with a small FastAPI gateway on the PC): room and heater temperatures, history with both sensors, heating settings, offset, alarm, manual drive.
- `http://<robot-ip>/pet` is a pixel-art pet screen served by the robot itself, no cloud and no install.

## How it works

```mermaid
flowchart LR
  subgraph Robot ["Robot: ESP32-S3 Zero"]
    S["SHT3X temp/RH + offset"] --> I["insight: comfort, trend,<br/>heater closed loop, bond"]
    T["touch"] --> R["state machine"]
    I --> R
    A["alarm + preheat<br/>UK time, NVS guards"] --> R
    R --> O["OLED face"]
    R --> SP["speaker"]
    R --> M["N20 motors"]
    R --> W["wake-up log"]
  end
  subgraph Node ["Heater node"]
    D["DHT22"] --> V["verify rise, lockout"]
    V --> SV["SG90 servo"]
  end
  R -- "Wi-Fi REST + device token" --> V
  SV -- "presses" --> H["heater timer"]
  H -. "warms" .-> S
  H -. "warms" .-> D
  R -. "BLE fallback" .-> SB["SwitchBot Bot"]
  R <-- "Wi-Fi" --> BE["FastAPI backend<br/>ASR, LLM + tools, TTS"]
  P["web app / phone"] -- "REST + Basic auth" --> R
```

Hardware: ESP32-S3 Zero, SSD1306 OLED, SHT3X, INMP441 mic, MAX98357A amp + speaker, HW-139 touch pad, 2 × N20 motors with driver, a heater node (ESP32 board, SG90 servo, DHT22), VL53L0X down-facing range sensor (see status). Wiring in [`docs/WIRING.md`](docs/WIRING.md). Photos and CAD sketches are in [`images/`](images).

## Safety by design

- Heating is **off by default**. Every press goes through one policy gate: master switch, 10 min cooldown, 3 presses/day, node lockout, and no automatic retry (a repeated press could change the heater's timer).
- Motors: short moves, watchdog, emergency stop on web and serial. **No autonomous driving**: there is no reliable obstacle or fall sensing.
- Secrets: API keys live only in the backend `.env`; Wi-Fi, web and node passwords only in `secrets.h`; both are git-ignored. The dashboard uses HTTP Basic auth and is meant for a trusted LAN only.

## Status: honest

| Part | State |
|---|---|
| Robot firmware compiles for ESP32-S3 (Arduino core 3.3.12, partition Huge APP) and runs on the robot | ✅ flashed and running |
| Heater node reachable from the robot over Wi-Fi, press request accepted | ✅ seen on hardware (HTTP 202) |
| Speaker, touch, alarm snooze counting, two-sensor display | ✅ seen on hardware |
| Robot asks aloud, double-tap triggers one press, end to end | ⏳ logic in firmware (`ask heat`), needs a full hardware run |
| Host unit tests (firmware logic) and backend tests | ✅ last recorded run: 102 + 30 and 62 |
| Servo travel on the real heater button | ⏳ angles not yet calibrated, test with `ServoTest30` first |
| Heater closed-loop verdict on a real morning, week of wake-up data | ⏳ needs more hardware runs |
| VL53L0X down-facing range sensor | ⚠️ unreliable (soldering fault); movement currently ignores it (`LASER_GUARD 0` in `config.h`), so keep the robot away from edges |

## Repository

```
firmware/CompanionRobot/   robot Arduino sketch (open CompanionRobot.ino)
firmware/HeaterNode/       Wi-Fi heater node (servo + DHT22)
firmware/ServoTest30/      bench test: one press movement
web/                       Aubree web app + gateway
backend/                   FastAPI voice backend
tools/                     compile.bat, make_offline_voices.py
tests/host/                g++ unit tests for the firmware logic
docs/                      setup (中文), wiring, API, hardware tests, product story
images/                    photos, CAD and screenshots
iterations/                earlier versions of the code
```

Setup: [`docs/SETUP_zh.md`](docs/SETUP_zh.md) · API: [`docs/WEB_API.md`](docs/WEB_API.md) · Story: [`docs/PRODUCT_STORY.md`](docs/PRODUCT_STORY.md)

## Credits

SwitchBot BLE protocol from [OpenWonderLabs/SwitchBotAPI-BLE](https://github.com/OpenWonderLabs/SwitchBotAPI-BLE). Built with Arduino-ESP32, Adafruit SSD1306/GFX, FastAPI, React. GenAI tools were used for coding assistance, declared in the report (policy category 2).
