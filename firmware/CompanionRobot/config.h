#pragma once
// ============================================================================
//  Companion Robot V6 - compile-time configuration
// ============================================================================
#include <Arduino.h>

#if __has_include("secrets.h")
#include "secrets.h"
#define SECRETS_PRESENT 1
#else
#include "secrets.example.h"
#define SECRETS_PRESENT 0
#endif

#define ROBOT_NAME        "Companion"          // working name, change when the robot gets its real name
#define FW_VERSION        "companion-v7.0.1"
#define ROBOT_AP_SSID     "AubreeBOT"
#define ROBOT_AP_IP       "192.168.4.1"
#ifndef ROBOT_AP_PASSWORD
#define ROBOT_AP_PASSWORD ""  // closed by default: never create an open network
#endif
#define WEB_USER          "companion"
#define HOSTNAME          "companion-robot"
#define BLE_DEVICE_NAME   "CompanionRobot"
#define NVS_NAMESPACE     "companion"

// ---------------------------------------------------------------------------
//  Audio (one I2S port, full duplex hardware, half duplex behaviour)
// ---------------------------------------------------------------------------
#define AUDIO_RATE            16000
#define AUDIO_BLOCK_FRAMES    160                // 10 ms per I2S transaction
#define AUDIO_PLAY_RING_BYTES 16384              // 512 ms of mono s16 PCM
#define AUDIO_MIC_RING_BYTES  16384
#define AUDIO_VOLUME_DEFAULT  45                 // percent (lowered: laptop USB could not supply louder peaks)
#define WIFI_TX_POWER         WIFI_POWER_8_5dBm  // reduced radio power = smaller current peaks
#define VOLUME_BROWNOUT_STEP  10                 // after a brownout reset, lower the saved volume by this much
#define VOLUME_AFTER_BROWNOUT_MIN 20             // ... but never below this
#define AUDIO_RAMP_MS         120                // fade each sound in over this long: no sudden current step
#define AUDIO_LIMIT_KNEE      16000              // soft limiter: peaks above this are compressed 4:1 (smaller current peaks)
#define BOOT_QUIET_MS         8000               // no voice clips right after power-on (avoids brownout with Wi-Fi start-up)
#define AUDIO_VOLUME_MAX      55                 // was 85; on USB power louder peaks cause brownout resets. hard ceiling: protects speaker, boost converter and avoids clipping
#define MIC_SLOT              0                  // 0 = first slot of each stereo frame (INMP441 L/R tied to GND)
#define MIC_SHIFT             14                 // 32-bit slot -> 16-bit sample (INMP441 is 24-bit left aligned)
#define MIC_COOLDOWN_MS       300                // mic stays deaf this long after playback ends
#define RECORD_TEST_MS        2000               // "r" command buffer length (RAM: 64 KB)

// ---------------------------------------------------------------------------
//  Voice turn (VAD)
// ---------------------------------------------------------------------------
#define VAD_CALIBRATE_MS      300
#define VAD_START_RATIO       2.5f
#define VAD_START_MIN_DELTA   300.0f
#define VAD_END_SILENCE_MS    900
#define VAD_NO_SPEECH_MS      5000               // give up if nobody speaks
#define VAD_MAX_RECORD_MS     10000
#define VOICE_HEADER_TIMEOUT_MS 45000
#define VOICE_STALL_MS        8000
#define VOICE_PREBUFFER_BYTES 6400               // 200 ms jitter buffer before playback starts
#define DISCOVERY_PORT        48765

// ---------------------------------------------------------------------------
//  Motors - safety first: no obstacle or cliff sensors on this robot
// ---------------------------------------------------------------------------
#define MOTOR_MAX_RUN_MS      1500               // any single step is clamped to this
#define MOTOR_MAX_SEQUENCE_MS 6000               // whole choreography hard limit
#define MOTOR_DEAD_TIME_MS    250                // a wheel rests this long before reversing (brownout fix, was 40)
#define MOTOR_PWM_HZ          5000               // LEDC PWM on IN1..IN4 (soft start)
#define MOTOR_DUTY_START_PCT  35                 // a wheel starting from rest begins here...
#define MOTOR_DUTY_MAX_PCT    80                 // ...and ramps up to this (100 = old full power)
#define MOTOR_SOFTSTART_MS    200
#define MOTOR_PAUSE_WHILE_AUDIO     1          // motors wait while the speaker plays (brownout fix)
#define MOTOR_RESUME_AFTER_AUDIO_MS 150        // let the 5 V rail recover before the motors start
#define MOTOR_MAX_PAUSE_MS          12000      // a motion still waiting after this is dropped
#define MOTOR_TEST_STEP_MS    1000

// ---------------------------------------------------------------------------
//  Touch (HW-139). Polarity must be confirmed with "touch test".
// ---------------------------------------------------------------------------
#define TOUCH_ACTIVE_HIGH     1
#define TOUCH_DEBOUNCE_MS     45
#define TOUCH_LONG_MS         1000
#define TOUCH_MULTI_WINDOW_MS 1500
#define TOUCH_MULTI_COUNT     3

// ---------------------------------------------------------------------------
//  Environment (SHT3X)
// ---------------------------------------------------------------------------
#define ENV_PERIOD_MS         5000
#define ENV_MEASURE_MS        20                 // high repeatability single shot needs <= 15.5 ms
#define ENV_STALE_MS          30000              // older than this = not valid for decisions
#define ENV_HISTORY_POINTS    120                // one point per minute -> 2 h in RAM

// ---------------------------------------------------------------------------
//  Alarm / heating
// ---------------------------------------------------------------------------
#define TZ_UK                 "GMT0BST,M3.5.0/1,M10.5.0/2"
#define ALARM_DEFAULT_HOUR    7
#define ALARM_DEFAULT_MIN     30
#define TARGET_TEMP_DEFAULT   20.0f
#define PREHEAT_DEFAULT_MIN   30
#define SNOOZE_DEFAULT_MIN    5
#define ALARM_MAX_SNOOZES     2                  // after this many snoozes a tap no longer snoozes
#define ALARM_VOLUME_STEP     15                 // each snooze makes the next ring this much louder (%)
#define ALARM_MUSIC           1                  // 1: the ring uses a short melody instead of the plain beeps (0 = old beeps)
#define OWNER_NAME            "Aubree"           // shouted by the alarm; re-run tools/make_offline_voices.py after changing
#define ALARM_RING_MAX_MS     600000UL           // stop ringing by itself after 10 minutes
#define ALARM_FIRE_WINDOW_S   300                // late by more than this (e.g. after reboot) = skip, never ring late

#define HEAT_PRESS_COOLDOWN_MS 600000UL          // at most one press per 10 minutes
#define HEAT_MAX_PRESSES_DAY   3

// ---- heater closed loop (insight.cpp) --------------------------------------
#define HEAT_VERIFY_WINDOW_MS  (30UL * 60UL * 1000UL)  // judge the press within 30 min
#define HEAT_CONFIRM_RISE_C    0.5f              // room warmed this much since the press = heater works
#define HEAT_FELL_C            0.5f              // room cooled this much since the press = probably switched OFF
#define HEAT_TIMER_HOURS       2                 // the user's heater switches itself off after 2 h
#define HEAT_END_DROP_C        0.4f              // drop from the peak that marks "the heater stopped"
#define HEAT_END_MIN_MS        (60UL * 60UL * 1000UL)  // only look for the end after 1 h of heating

// ---- comfort (relative to targetTemp) -----------------------------------------
#define COMFORT_COLD_BELOW     3.0f              // target - 3 C or colder = cold
#define COMFORT_CHILLY_BELOW   1.0f              // target - 1 C = chilly
#define COMFORT_WARM_ABOVE     2.5f              // target + 2.5 C = warm
#define COMFORT_HOT_C          27.0f             // absolute
#define HUMID_DRY_BELOW        30.0f
#define HUMID_DAMP_ABOVE       65.0f             // UK homes: sustained >65-70 %RH = mould risk

// ---- bond meter (Tamagotchi-ish) ----------------------------------------------
#define BOND_DECAY_EVERY_MS    (15UL * 60UL * 1000UL)  // -1 every 15 min without attention (daytime only)
#define BOND_LONELY_BELOW      25                // grumpy idle face below this

// ---- environment reactions (robot_state.cpp) -----------------------------------
#define REMARK_MIN_GAP_MS      (40UL * 60UL * 1000UL)  // at most one unprompted comfort remark per 40 min
#define ASK_HEAT_GAP_MS        (60UL * 60UL * 1000UL)  // ask "want heating?" at most once an hour
#define ASK_HEAT_WINDOW_MS     20000             // time to confirm with a triple tap
#define PRESENCE_MS            (10UL * 60UL * 1000UL)  // "user is here" = touched / talked within 10 min

// ---- proximity: VL53L0X laser distance sensor on the shared I2C bus (address 0x29) ----------------
// Library needed (Arduino Library Manager): "VL53L0X" by Pololu. Without it the firmware still builds,
// proximity reports "not available" and NO obstacle protection is active.
#define PROX_POLL_MS            50       // one measurement every 50 ms
#define PROX_VALID_MAX_MM       1200     // reliable range of the default mode; beyond = "nothing in range"
#define PROX_FAR_MM             2000     // value used for "nothing in range" inside the filter
#define PROX_STALE_MS           400      // a reading older than this is "no data"
#define PROX_OBSTACLE_MM        120      // legacy presence tracker only; motor limits use surface_guard.h
#define PROX_OBSTACLE_HITS      2        // consecutive readings (100 ms) needed to stop
#define PROX_NEAR_MM            600      // someone is "here" when nearer than this ...
#define PROX_NEAR_HYST_MM       100      // ... and gone when farther than NEAR + this
#define PROX_NEAR_CONFIRM_MS    800      // must stay near this long to count as arrived
#define PROX_FAR_CONFIRM_MS     3000     // must stay away this long to count as left
#define GREET_COOLDOWN_MS       (30UL * 60UL * 1000UL)   // at most one greeting per 30 min
#define GREET_QUIET_START_H     22       // no spoken greeting from 22:00 ...
#define GREET_QUIET_END_H       7        // ... until 07:00 local time
#define WAKE_NEAR_MM            800      // "got up" = walked up to the robot (nearer than this) ...
#define WAKE_HOLD_MS            3000     // ... and stayed there this long
#define WAKE_NEED_FAR_MS        2000     // ... after the robot saw an empty/far scene first (arrival, not a fixed object)

// ---- heater node (second ESP32-S3 with the servo that presses the timer's BOOST button) ----------------------------
// NODE_HOST / NODE_TOKEN live in secrets.h (never printed). With NODE_HOST empty the robot keeps using the SwitchBot BLE Bot.
#ifndef NODE_HOST
#define NODE_HOST ""
#endif
#ifndef NODE_TOKEN
#define NODE_TOKEN ""
#endif
#define NODE_POLL_MS           5000      // read the node's /status this often
#define NODE_STALE_MS          20000     // an answer older than this counts as "node not reachable"
#define NODE_CONNECT_MS        2000
#define NODE_READ_MS           3000

// ---------------------------------------------------------------------------
//  SwitchBot BLE
// ---------------------------------------------------------------------------
#define BOT_SCAN_SECONDS      5
#define BOT_CONNECT_TIMEOUT_MS 8000
#define BOT_RESPONSE_TIMEOUT_MS 4000

// ---------------------------------------------------------------------------
//  Display
// ---------------------------------------------------------------------------
#define OLED_W                128
#define OLED_H                64

// ---- distance-sensor guard (VL53L0X) ----
// 0 = movement ignores the range sensor completely (wiring fault, sensor unusable). Manual drive and the alarm spin work
//     without it. The guard code stays in the firmware: set back to 1 once the sensor is repaired.
// 1 = original behaviour: every move needs a fresh, calibrated range reading.
// Explore / autonomous walks still require the verified floor guard in both settings.
#define LASER_GUARD           0
// Alarm: shuffle forward then back by the same time (net movement about zero). NO fall sensor: keep the robot away from edges.
#define ALARM_MOVE            1
#define ALARM_SPIN_MS         350
#define ALARM_MOVE_WITH_SOUND 1                  // 1: spin WHILE the alarm sound plays (needs a strong 5V supply; on weak USB power the
                                                 //    board may brown out and reset: set 0 to alternate sound and spin again)
#define ALARM_SPIN_GAP_MS     1200
