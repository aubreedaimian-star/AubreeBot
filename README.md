<h1 align="center">Aubree</h1>
<p align="center"><b>A desk robot that senses a cold room, asks before heating it, and checks that the heater really came on.</b></p>
<p align="center">
  <img src="https://img.shields.io/badge/ESP32--S3-Arduino--ESP32%203.3.12-1f6f8b" alt="ESP32-S3">
  <img src="https://img.shields.io/badge/UCL-CASA0016-8a7440" alt="CASA0016">
  <img src="https://img.shields.io/badge/status-working%20prototype-5b8c5a" alt="status">
</p>

<p align="center">
  <img src="images/robot_plush_front.jpg" height="250" alt="Aubree with its plush cover and OLED heart eyes">
  <img src="images/robot_oled_angle.jpg" height="250" alt="The wire-frame build with OLED eyes">
  <img src="images/heater_node_enclosure.jpg" height="250" alt="The heater node with servo">
</p>

UCL **CASA0016** *Making, Designing and Building Connected Sensor Systems* · DIY Environmental Monitoring · Aubree Dai, MSc Connected Environments.

| Sense | Understand | Decide | Act | Verify |
|---|---|---|---|---|
| SHT3X in the robot, DHT22 at the heater, microphone, touch | comfort against your target, 30 min trend, humidity class | it only **asks**; a double-tap is consent | Wi-Fi servo presses the heater button; OLED face, voice, wheels | the room itself must show a rise, otherwise no "warm" |

**Contents:** [Problem](#the-problem-two-reasons-i-cant-get-up) · [Sensing](#sensing-the-environment) · [Closed loop](#closing-the-loop-with-one-thermometer) · [Consent](#it-offers-never-decides) · [Build journey](#build-journey) · [Architecture](#how-it-works) · [Safety](#safety-by-design) · [Evaluation](#evaluation-what-worked-what-broke-what-is-still-open) · [Reproduce it](#reproduce-it) · [Repository](#repository)

---

## The problem: two reasons I can't get up

**1. The room is freezing.** My heater has a timer that runs for two hours at most. Set it at midnight and it is off long before my alarm. I wake up in a cold room, so I stay under the duvet.

**2. The alarm is too easy to kill.** A phone alarm is one thumb away. Swipe, snooze, swipe, it's 10 a.m.

Two different problems, environment and behaviour, that both end the same way: still in bed.

| | Before | With Aubree |
|---|---|---|
| Room at alarm time | heater's 2 h timer ran out hours ago | robot asks, I double-tap, a servo presses the heater button, then it **checks the room really warmed up** |
| Alarm | swipe to dismiss | max **2 snoozes**, each round louder and ruder, then it refuses: *"Nope. No more snoozes. Get up, Aubree!"* |
| Knowing if it worked | you don't | **wake-up log**: minutes to get up, snoozes, room temperature at ring and at get-up, last 7 mornings |

## Sensing the environment

| Sensor | Where | What it gives |
|---|---|---|
| SHT3X (±0.2 °C, datasheet) | inside the robot | room temperature and humidity, one sample a minute kept in history |
| DHT22 (±0.5 °C, datasheet) | at the heater node | a second reading from a second place, used for the heater check |
| INMP441 microphone | robot | voice conversation |
| HW-139 touch pad | robot | pet, wake, double-tap = consent |

**Two sensors, two places.** The SHT3X sits next to a warm ESP32, so it reads high. Room temperature is the SHT3X reading plus a user-set offset (−5 to +5 °C, in the web app's Settings). Humidity is not corrected. The DHT22 sits at the heater side and is shown separately, as a second line in the history chart.

<table>
  <tr>
    <td><img src="images/web_room_climate_idle.jpg" width="230" alt="Web app, room climate"></td>
    <td><img src="images/web_heating_tab.jpg" width="230" alt="Web app, heating tab"></td>
    <td valign="top"><b>Real screenshots.</b> Room and radiator temperatures side by side, comfort score, trend, the heater check ("watching for a rise") and the daily press counter. Nothing in these screens is mocked.</td>
  </tr>
</table>

**Comfort and trend.** Comfort (cold / chilly / comfy / warm / hot) is judged against *your* target temperature with hysteresis, plus a 0 to 100 comfort score and humidity classes (dry / ok / damp). Trend is the least-squares slope over the last 30 minutes, in °C per hour.

## Closing the loop with one thermometer

A SwitchBot Bot can only say *"I pressed the button."* It cannot know whether the heater is on, and the same press could switch it **off**. Most smart-home setups stop there and report "heating on".

Aubree doesn't trust the press. After every press it watches the room:

```
press ─▶ watching ─▶ +0.5 °C within 30 min ─▶ CONFIRMED  "Room's warming up. You're welcome."
                  ├▶ no rise                 ─▶ NO_RISE    "I think the heater is off. Go check, Aubree."
                  └▶ room got colder         ─▶ FELL       (the press probably switched it off)
CONFIRMED ─▶ room turns down from its peak after ≥1 h ─▶ TIMER ENDED  "The heater just gave up. Two hours, as usual."
```

The heater node applies the same rule to its own DHT22 (thresholds in [`firmware/HeaterNode/node_config.h`](firmware/HeaterNode/node_config.h)), and a missing reading is reported as `no_data`, never guessed. That turns a blind actuator into a **closed control loop**. Every verdict is labelled *inferred from room temperature* on screen, in the API and in what the AI is allowed to say.

## It offers, never decides

When the room is below your target by a margin you set in the web app, and you are around, the robot asks out loud: *"It's freezing. Double-tap me and I'll turn the heater on."* Two taps on the touch pad within 20 seconds are the yes. It asks at most about once every 90 minutes, only between 07:00 and 22:00, and unattended heating stays **off by default**.

The serial command `ask heat` makes it ask now, for testing; it prints why it will not ask (asleep, cooldown, heater node refuses, heating control off).

## Personality: Tamagotchi × Aibo, with attitude

- **Aibo**: a body and a face. 23 OLED expressions, small N20 motor gestures (shiver when cold, shuffle forward and back while the alarm rings), touch gestures, real voice conversation.
- **Tamagotchi**: a **bond meter** that grows when you pet it or talk to it and slowly decays when you ignore it. Neglect it and it greets you with *"Oh, so you do remember me."*
- **Voice**: 23 short offline lines for the moments that matter (alarm, heater verdicts, comfort), plus full conversation through a backend (speech-to-text, then an LLM with tool calls, then TTS). The AI sees a live snapshot of the room, the alarm and the heater check, and can only act through tools that report honestly whether something really happened.

<table>
  <tr>
    <td><img src="images/robot_plush_front.jpg" width="170" alt="Heart eyes"></td>
    <td><img src="images/robot_plush_sleeping.jpg" width="230" alt="Sleeping face"></td>
    <td valign="top">The same OLED, different moods: awake, sleeping, heart eyes. Expressions live in <a href="assets/expressions"><code>assets/expressions</code></a>.</td>
  </tr>
</table>

## Build journey

### Hardware: from loose parts to a plush cube

<table>
  <tr>
    <td align="center"><img src="images/robot_parts_bench.jpg" height="230"><br><sub><b>1. Bench.</b> Copper-wire frame with N20 motors and a gear wheel, speaker and a bare ESP32 board</sub></td>
    <td align="center"><img src="images/robot_programming_setup.jpg" height="230"><br><sub><b>2. First faces.</b> OLED and touch pad tests from the Arduino IDE, cube taped to the laptop</sub></td>
    <td align="center"><img src="images/robot_wiring_sht3x.jpg" height="230"><br><sub><b>3. Sensing.</b> SHT3X (purple board) wired onto the I²C bus, face asleep with Zzz</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="images/robot_oled_front.jpg" height="230"><br><sub><b>4. Eyes.</b> SSD1306 OLED mounted in the frame</sub></td>
    <td align="center"><img src="images/robot_plush_front.jpg" height="230"><br><sub><b>5. Skin.</b> Plush cover and heart eyes</sub></td>
    <td align="center"><img src="images/heater_node_enclosure.jpg" height="230"><br><sub><b>6. Heater node.</b> Printed box, SG90 servo, ESP32, DHT22</sub></td>
  </tr>
</table>

### The heater node: design on paper first

<table>
  <tr>
    <td align="center"><img src="images/servo_mount_sketch.jpg" height="200"><br><sub>Servo mount sketched over the heater button</sub></td>
    <td align="center"><img src="images/dht22_enclosure_sketch.jpg" height="200"><br><sub>DHT22 enclosure sketch</sub></td>
    <td align="center"><img src="images/dht22_cad_base.jpg" height="200"><br><sub>Enclosure CAD, base</sub></td>
    <td align="center"><img src="images/dht22_cad_closeup.jpg" height="200"><br><sub>Enclosure CAD, close-up</sub></td>
  </tr>
</table>

### Software: five days of iterations

Each step kept the previous version in [`iterations/`](iterations), so the history is real rather than reconstructed.

| Date | Step |
|---|---|
| 12 Dec | first sketches |
| 13 Dec | sprite-based OLED expressions, then firmware **v2.1** |
| 14 Dec | v2.1 stable, then the personality layer (bond meter, moods, voice lines) |
| 15 Dec | `bit` macro collision fixed, offline voice clips, alarm sound, proximity sensor code |
| 16 Dec | second thermometer (DHT22) and offset-corrected robot reading, heating prompt with double-tap consent, alarm that moves while it rings, web app showing both sensors |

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

- `web/` is the Aubree web app (React, with a small FastAPI gateway on the PC): room and heater temperatures, history with both sensors, heating settings, offset, alarm, manual drive.
- `http://<robot-ip>/pet` is a pixel-art pet screen served by the robot itself, with no cloud and no install.

## Safety by design

- Heating is **off by default**. Every press goes through one policy gate: master switch, 10 min cooldown, 3 presses a day, node lockout, and no automatic retry (a repeated press could change the heater's timer).
- Motors: short moves, watchdog, emergency stop on web and serial. **No autonomous driving**: there is no reliable obstacle or fall sensing.
- Secrets: API keys live only in the backend `.env`; Wi-Fi, web and node passwords only in `secrets.h`; both are git-ignored. The dashboard uses HTTP Basic auth and is meant for a trusted LAN only.

## Evaluation: what worked, what broke, what is still open

| Part | State |
|---|---|
| Robot firmware builds for ESP32-S3 (Arduino core 3.3.12, partition Huge APP) and runs on the robot | ✅ flashed and running |
| Heater node reachable from the robot over Wi-Fi, press request accepted | ✅ seen on hardware (HTTP 202) |
| Speaker, touch, alarm snooze counting, two-sensor display | ✅ seen on hardware |
| Host unit tests (firmware logic) and backend tests | ✅ last recorded run: 102 + 30 and 62 |
| Robot asks aloud, double-tap triggers one press, end to end | ⏳ logic in firmware (`ask heat`), needs a full hardware run |
| Servo travel on the real heater button | ⏳ angles not yet calibrated, test with `firmware/ServoTest30` first |
| Heater verdict on a real morning, a week of wake-up data | ⏳ needs more runs |
| VL53L0X down-facing range sensor | ⚠️ unreliable (soldering fault); movement currently ignores it (`LASER_GUARD 0` in `config.h`), so keep the robot away from edges |

**Things that broke, and what they taught me**
- *The sketch did not fit.* The firmware with its embedded voice and sound clips overflowed the default partition; switching to the Huge APP scheme fixed it and is now part of the setup.
- *A macro called `bit` collided with a local variable.* Renamed; a reminder that Arduino headers leak names.
- *Loud audio on USB power browned the board out.* Volume is capped, and the motors pause while audio plays.
- *The microphone data pin is GPIO3, not GPIO4.* The pin table below says so, so nobody "fixes" it back.
- *A soldering problem made the range sensor unreliable.* The honest response was to remove the dependency for now, not to pretend it works.

## Reproduce it

**Robot** (ESP32-S3 Zero). Arduino IDE 2.3.10, board package esp32 3.3.12, board *ESP32S3 Dev Module*, USB CDC On Boot *Enabled*, Partition Scheme *Huge APP (3MB No OTA/1MB SPIFFS)*, serial 115200. Copy `firmware/CompanionRobot/secrets.example.h` to `secrets.h` and fill in Wi-Fi and passwords, then open `CompanionRobot.ino` and upload (hold BOOT, tap RST, release).

| Function | Pin |
|---|---|
| I²C SDA / SCL (OLED 0x3C, SHT3X 0x44, VL53L0X 0x29) | GPIO 2 / 1 |
| I²S BCLK / WS / DOUT (speaker) | GPIO 8 / 7 / 9 |
| I²S DIN (microphone) | **GPIO 3** (not 4) |
| Touch pad | GPIO 6 |
| Motors | GPIO 13, 12, 11, 10 |
| Heater node: servo / DHT22 | GPIO 4 / 5 |

**Heater node.** Open `firmware/HeaterNode`, fill its `secrets.h` (Wi-Fi and a device token of at least 12 characters), upload. Serial commands: `help`, `status`, `press`, `angle <deg>`, `rest`, `release`. The servo angles are not calibrated for any particular mount: use `firmware/ServoTest30` and `angle` first.

**Web app.** In `web/`: `npm install`, `npm run build`, then start the gateway as described in [`docs/SETUP_zh.md`](docs/SETUP_zh.md).

**Backend.** In `backend/`: create `.env` with the speech and language model keys. Keys are only ever read there.

## Repository

```
firmware/CompanionRobot/   robot Arduino sketch (open CompanionRobot.ino)
firmware/HeaterNode/       Wi-Fi heater node (servo + DHT22)
firmware/ServoTest30/      bench test: one press movement
web/                       Aubree web app + gateway
backend/                   FastAPI voice backend
assets/                    expression sprites
tools/                     compile.bat, make_offline_voices.py
tests/host/                g++ unit tests for the firmware logic
docs/                      setup (中文), wiring, API, hardware tests, product story
images/                    photos, CAD and screenshots
iterations/                earlier versions of the code
```

Setup: [`docs/SETUP_zh.md`](docs/SETUP_zh.md) · Wiring: [`docs/WIRING.md`](docs/WIRING.md) · API: [`docs/WEB_API.md`](docs/WEB_API.md) · Story: [`docs/PRODUCT_STORY.md`](docs/PRODUCT_STORY.md)

## Credits

SwitchBot BLE protocol from [OpenWonderLabs/SwitchBotAPI-BLE](https://github.com/OpenWonderLabs/SwitchBotAPI-BLE). Built with Arduino-ESP32, Adafruit SSD1306/GFX, FastAPI, React. GenAI tools were used for coding assistance, declared in the report (policy category 2).
