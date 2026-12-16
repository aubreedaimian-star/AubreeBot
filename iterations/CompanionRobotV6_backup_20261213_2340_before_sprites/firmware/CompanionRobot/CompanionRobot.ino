// ============================================================================
//  Companion Robot V6 (working name) - UCL Connected Environments MSc personal project
//  ESP32-S3 Zero | SSD1306 | SHT3X | INMP441 + MAX98357A (I2S) | HW-139 | 2x N20 | SwitchBot Bot
//
//  Sense -> Understand -> Decide -> Act -> Respond
//
//  Board: ESP32S3 Dev Module, USB CDC On Boot: Enabled, PSRAM: Disabled, Flash 4MB,
//         Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)"  (Wi-Fi + BLE does not fit 1.2 MB)
//  Serial Monitor: 115200 baud, line ending "Newline". Type "help".
//
//  Task layout
//    loop() core 1 prio 1 : touch, SHT3X, OLED, state machine, motors, web server, serial
//    audio  core 1 prio 5 : sole owner of I2S, continuous output (silence when idle)
//    voice  core 0 prio 3 : backend conversation (HTTP upload / streamed reply)
//    ble    core 0 prio 2 : SwitchBot scan / connect / press
//    esp_timer            : motor watchdog (forces motor pins LOW if loop() stalls)
// ============================================================================
#include <Wire.h>
#include "config.h"
#include "pins.h"
#include "settings.h"
#include "eventlog.h"
#include "motor.h"
#include "touch.h"
#include "proximity.h"
#include "heater_node.h"
#include "environment.h"
#include "display.h"
#include "audio.h"
#include "sounds.h"
#include "netclient.h"
#include "voice_client.h"
#include "switchbot.h"
#include "alarm.h"
#include "robot_state.h"
#include "web_server.h"
#include "diagnostics.h"

void setup() {
  // motors first: make sure both channels are off before anything else happens
  motor::begin();

  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 1500) delay(10);   // USB CDC: give the monitor a moment, never block boot
  eventlog::begin();
  Serial.printf("\n=== %s %s ===\n", ROBOT_NAME, FW_VERSION);
  LOGI("BOOT", "reset reason: %s", diag::resetReason());
  if (diag::brownoutAtBoot()) LOGE("BOOT", "last reset was a BROWNOUT - check power under motor load");
  if (!SECRETS_PRESENT) LOGE("BOOT", "secrets.h missing: copy secrets.example.h to secrets.h (running offline)");

  settings::begin();
  // Self-protection: if the supply sagged last time (usually the speaker on a weak USB port),
  // speak more quietly from now on instead of rebooting again. The user can raise it with "vol".
  if (diag::brownoutAtBoot() && settings::get().volume > VOLUME_AFTER_BROWNOUT_MIN) {
    uint8_t v = settings::get().volume;
    v = (v - VOLUME_BROWNOUT_STEP < VOLUME_AFTER_BROWNOUT_MIN) ? VOLUME_AFTER_BROWNOUT_MIN : v - VOLUME_BROWNOUT_STEP;
    settings::get().volume = v;
    settings::save();
    LOGE("POWER", "brownout last boot: volume lowered to %u%% to protect the supply", (unsigned)v);
  }
  motor::setInvert(settings::get().invertA, settings::get().invertB);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(100000);
  display::begin();                 // failure is logged, robot keeps running
  env::begin();
  touch::begin();
  proximity::begin();               // laser distance sensor; failure is logged, robot keeps running

  if (audio::begin()) audio::setVolume(settings::get().volume);

  robot::begin();
  node::begin();                    // Wi-Fi press node (only active when NODE_HOST is set in secrets.h)
  net::begin();
  net::timeBegin();
  voice::begin();
  bot::begin();
  alarm_clock::begin();
  web::begin();
  diag::begin();

  if (audio::ok()) sounds::chirp(sounds::WAKE);
  LOGI("BOOT", "ready, free heap %u", (unsigned)ESP.getFreeHeap());
}

void loop() {
  uint32_t now = millis();

  // safety-relevant work first
  motor::update(now);
  proximity::update(now);
  proximity::guard(now);            // stops a deliberate forward drive before an obstacle

  touch::Event te = touch::update(now);
  if (!diag::consumeTouch(te)) robot::onTouch(te);

  env::update(now);
  net::loop();
  robot::update(now);
  demo::update(now);
  diag::update(now);
  web::update();
  motor::update(millis());          // again, after the slower steps above
  display::update(millis());

  // boot screen -> normal life
  static bool booted = false;
  if (!booted && now > 1800) {
    booted = true;
    robot::wake();
  }
  delay(1);                         // yield; no long delays anywhere in loop()
}
