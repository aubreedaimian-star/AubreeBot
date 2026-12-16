#pragma once
// Heater press node - ESP32-S3 Zero #2 + SG90 servo + DHT22 next to the radiator.
// All numbers that need calibrating on the real heater are here.

// ---- pins (GPIO 1..13 are free on the S3 Zero; this board is separate from the robot) ----
#define PIN_SERVO   4      // SG90 signal (orange/yellow). Servo power from the 5V pin, NOT from a GPIO.
#define PIN_DHT     5      // DHT22 module DAT (module has its own pull-up; bare chip needs 4.7-10 kOhm to 3V3)

// ---- servo (calibrate: use "angle <deg>" on serial, small steps, until the button just clicks) ----
#define SERVO_REST_DEG        90     // arm clear of the button (= 1500 us, the centre used in the bench test)
#define SERVO_PRESS_DEG       135    // centre +45 deg: bench-tested on the real SIR 021 (one short press = one BOOST step)
#define SERVO_MIN_DEG         30     // hard limits for every command
#define SERVO_MAX_DEG         150
#define SERVO_US_AT_0DEG      500
#define SERVO_US_AT_180DEG    2500   // same mapping as the bench test: 90 deg = 1500 us, 135 deg = 2000 us
#define SERVO_STEP_DEG        45     // one jump, like the bench test (no brownout seen); lower it to move gently
#define SERVO_STEP_MS         20
#define PRESS_HOLD_MS         150    // shortened from the bench-tested 200 ms; not yet tested on the heater

// ---- safety: a second press can change or cancel the heater timer ----
#define PRESS_LOCKOUT_MS      (10UL * 60UL * 1000UL)   // no second press for 10 min (never an automatic retry)

// ---- closed-loop verification from the DHT22 air temperature ----
#define TEMP_INTERVAL_MS      3000   // DHT22 needs >= 2 s between reads
#define VERIFY_RISE_C         2.0f   // air next to the radiator must warm by this much (GUESS: calibrate on the real heater) ...
#define VERIFY_WINDOW_MS      (20UL * 60UL * 1000UL)   // ... within this time after the press
#define TEMP_STALE_MS         30000  // a reading older than this is "no data"
