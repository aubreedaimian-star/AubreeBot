// ServoTest30 - bench test ONLY. Not part of HeaterNode, does not use Wi-Fi, no heating logic.
// Type 1 in the Serial Monitor -> servo goes REST+30 deg, holds 150 ms, returns to REST.
// Servo signal GPIO4 (same as HeaterNode). Servo power from the 5V pin, not from a GPIO.
// Board: ESP32S3 Dev Module, USB CDC On Boot Enabled, 115200, "Both NL & CR".
#include <Arduino.h>

#define PIN_SERVO     4
#define REST_DEG      90     // same rest angle as HeaterNode
#define MOVE_DEG      30     // requested test movement
#define HOLD_MS       150    // requested hold time
#define US_AT_0DEG    500    // same mapping as HeaterNode: 90 deg = 1500 us
#define US_AT_180DEG  2500
#define MIN_DEG       30     // hard limits, same as HeaterNode
#define MAX_DEG       150

static uint32_t usToDuty(int us) { return (uint32_t)us * (1UL << 14) / 20000UL; }  // 50 Hz, 14 bit
static void servoDeg(int deg) {
  deg = constrain(deg, MIN_DEG, MAX_DEG);
  int us = US_AT_0DEG + (long)(US_AT_180DEG - US_AT_0DEG) * deg / 180;
  ledcWrite(PIN_SERVO, usToDuty(us));
}

static void testMove() {
  int target = REST_DEG + MOVE_DEG;
  if (!ledcAttach(PIN_SERVO, 50, 14)) { Serial.println("[ERR] ledcAttach failed"); return; }
  servoDeg(REST_DEG);  delay(300);               // make sure we start from rest
  Serial.printf("[TEST] -> %d deg, hold %d ms, back to %d deg\n", target, HOLD_MS, REST_DEG);
  servoDeg(target);    delay(HOLD_MS);
  servoDeg(REST_DEG);  delay(400);               // give it time to arrive
  ledcDetach(PIN_SERVO); pinMode(PIN_SERVO, INPUT);   // release, no buzzing/twitching
  Serial.println("[TEST] done, servo released");
}

void setup() {
  pinMode(PIN_SERVO, INPUT);                     // released at boot: no twitch on power-up
  Serial.begin(115200);
  delay(500);
  Serial.println("\nServoTest30 ready. Send 1 = move +30 deg for 150 ms and return.");
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '1') testMove();                    // ignore CR/LF and anything else
  }
}
