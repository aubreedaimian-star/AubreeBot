// "demo full": the final demonstration as a real, non-blocking sequence. Every step uses the
// real module (real SHT3X value, real motors, real alarm path, real SwitchBot policy, real
// backend TTS when online). Steps that cannot run are skipped and the reason is printed -
// nothing is faked. The live voice conversation still needs a human: the demo ends by
// inviting a long press.
#include "diagnostics.h"
#include "config.h"
#include "robot_state.h"
#include "display.h"
#include "sounds.h"
#include "audio.h"
#include "motor.h"
#include "environment.h"
#include "alarm.h"
#include "switchbot.h"
#include "settings.h"
#include "voice_client.h"
#include "netclient.h"
#include "eventlog.h"

namespace demo {

enum Step { D_OFF, D_HELLO, D_PET, D_ENV, D_ENV_WAIT, D_COLD, D_HEAT_WAIT, D_ALARM, D_SNOOZE, D_REWAKE, D_STOP_ALARM, D_DASH, D_END };
static Step g_step = D_OFF;
static uint32_t g_at = 0;
static bool g_simple = false;

bool running() { return g_step != D_OFF; }

static void go(Step s) {
  g_step = s;
  g_at = millis();
}

void abort() {
  if (g_step == D_OFF) return;
  g_step = D_OFF;
  Serial.println("[DEMO] aborted");
}

void start() {
  g_simple = false;
  Serial.println("[DEMO] full demonstration starting (type x to abort)");
  go(D_HELLO);
}

void startSimple() {
  g_simple = true;
  Serial.println("[DEMO] short local demo");
  go(D_HELLO);
}

static bool idleAudio(uint32_t minMs) { return millis() - g_at > minMs && !audio::isPlaying() && !motor::busy(); }

void update(uint32_t now) {
  switch (g_step) {
    case D_OFF: return;

    case D_HELLO:
      if (now - g_at < 50) {
        Serial.println("[DEMO] 1. wake up and greet");
        robot::wake();
        g_at -= 50;   // run once
      }
      if (idleAudio(2500)) go(D_PET);
      break;

    case D_PET:
      if (now - g_at < 50) {
        Serial.println("[DEMO] 2. being petted (simulated tap -> same code path as the touch sensor)");
        robot::onTouch(touch::TAP);
        g_at -= 50;
      }
      if (idleAudio(3000)) go(g_simple ? D_DASH : D_ENV);
      break;

    case D_ENV: {
      env::Reading r = env::read();
      Serial.println("[DEMO] 3. room report from the real SHT3X");
      display::setExpr(display::INFO);
      if (!r.valid) {
        Serial.printf("[DEMO]    SKIPPED: no valid reading (%s)\n", env::lastError());
        display::caption("No sensor data", 3000);
        go(D_ALARM);
        break;
      }
      char t[96];
      snprintf(t, sizeof(t), "It's %.1f degrees and %.0f percent humidity in here.", r.tempC, r.humidity);
      Serial.printf("[DEMO]    %s\n", t);
      if (net::connected() && voice::say(t)) {
        Serial.println("[DEMO]    speaking through backend TTS");
      } else {
        Serial.println("[DEMO]    offline: showing on screen only (no TTS without backend)");
        char c[24];
        snprintf(c, sizeof(c), "%.1fC  %.0f%%", r.tempC, r.humidity);
        display::caption(c, 4000);
      }
      go(D_ENV_WAIT);
      break;
    }

    case D_ENV_WAIT:
      if (now - g_at > 4000 && voice::phase() == voice::IDLE && !audio::isPlaying()) go(D_COLD);
      if (now - g_at > 30000) go(D_COLD);
      break;

    case D_COLD: {
      env::Reading r = env::read();
      const Settings& s = settings::get();
      Serial.printf("[DEMO] 4. heating decision: room %.1f C, target %.1f C\n", r.tempC, s.targetTemp);
      if (r.tempC >= s.targetTemp) {
        Serial.println("[DEMO]    warm enough: no press (this is the correct behaviour)");
        go(D_ALARM);
        break;
      }
      display::setExpr(display::COLD);
      sounds::phrase(sounds::COLD);
      heater::Decision d = heater::press("demo");
      Serial.printf("[DEMO]    SwitchBot press %s: %s\n", d.allowed ? "requested" : "NOT sent", d.reason);
      go(d.allowed ? D_HEAT_WAIT : D_ALARM);
      break;
    }

    case D_HEAT_WAIT: {
      bot::Status b = bot::status();
      if (!b.busy && now - g_at > 1000) {
        Serial.printf("[DEMO]    result: %s (%s). Heater state itself is unknown.\n", bot::stateName(b.press), b.detail);
        display::caption(b.press == bot::FAILED ? "Bot failed" : "Bot pressed", 3000);
        go(D_ALARM);
      } else if (now - g_at > 20000) {
        Serial.println("[DEMO]    Bot did not finish in 20 s");
        go(D_ALARM);
      }
      break;
    }

    case D_ALARM:
      if (now - g_at < 50) {
        Serial.println("[DEMO] 5. alarm rings (real alarm path)");
        alarm_clock::startTest();
        g_at -= 50;
      }
      if (now - g_at > 7000) go(D_SNOOZE);
      break;

    case D_SNOOZE:
      Serial.println("[DEMO] 6. tap = snooze (simulated tap). Demo shortens the snooze to 20 s.");
      robot::onTouch(touch::TAP);
      alarm_clock::snoozeSeconds(20);
      go(D_REWAKE);
      break;

    case D_REWAKE:
      if (alarm_clock::ringing() && now - g_at > 1000) {
        Serial.println("[DEMO] 7. snooze over, ringing again");
        go(D_STOP_ALARM);
      } else if (now - g_at > 40000) {
        Serial.println("[DEMO]    alarm did not ring again (unexpected) - check log");
        go(D_DASH);
      }
      break;

    case D_STOP_ALARM:
      if (now - g_at > 5000) {
        Serial.println("[DEMO] 8. long press = stop alarm (simulated long press)");
        robot::onTouch(touch::LONG_PRESS);
        go(D_DASH);
      }
      break;

    case D_DASH:
      if (now - g_at > 3500 && !audio::isPlaying()) {
        if (net::connected()) {
          Serial.print("[DEMO] 9. open the dashboard on the phone: http://");
          Serial.println(WiFi.localIP());
          char c[24];
          snprintf(c, sizeof(c), "%s", WiFi.localIP().toString().c_str());
          display::caption(c, 8000);
        } else {
          Serial.println("[DEMO] 9. dashboard needs Wi-Fi: SKIPPED (offline)");
        }
        go(D_END);
      }
      break;

    case D_END:
      if (now - g_at > 2000) {
        Serial.println(g_simple ? "[DEMO] done" : "[DEMO] done. Live part: long-press the touch pad and ask \"What's the temperature?\"");
        g_step = D_OFF;
      }
      break;
  }
}

}  // namespace demo
