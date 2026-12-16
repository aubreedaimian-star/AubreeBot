// Servo debug mode for the heater node (ESP32-S3 Zero, core 3.x). Signal = GPIO4.
// Serial monitor: 115200, line ending "Newline".
// WARNING: "p" really presses the button (no 10-minute lockout here).
//
//   90      move to an angle (30..150)
//   p       one press: rest -> press -> hold -> rest
//   s 130   set press angle
//   h 300   set hold time in ms
//   r       release the signal
//   ?       show settings

const int PIN_SERVO = 4;
const int MIN_DEG = 30, MAX_DEG = 150;
const int REST_DEG = 90;
int pressDeg = 135;
int holdMs = 150;
bool attached = false;

void moveTo(int deg) {
  deg = constrain(deg, MIN_DEG, MAX_DEG);
  if (!attached) attached = ledcAttach(PIN_SERVO, 50, 14);
  if (!attached) { Serial.println("ledcAttach failed"); return; }
  uint32_t us = 500 + (deg * 2000L) / 180;
  ledcWrite(PIN_SERVO, us * 16383UL / 20000UL);
  Serial.printf("angle %d deg (%lu us)\n", deg, (unsigned long)us);
}

void release() {
  if (attached) { ledcDetach(PIN_SERVO); pinMode(PIN_SERVO, INPUT); attached = false; }
  Serial.println("released");
}

void show() {
  Serial.printf("rest=%d press=%d hold=%d ms | commands: <angle>, p, s <deg>, h <ms>, r, ?\n",
                REST_DEG, pressDeg, holdMs);
}

void setup() {
  Serial.begin(115200);
  delay(2000);
  show();                       // the servo does not move until you send a command
}

void loop() {
  if (!Serial.available()) return;
  String c = Serial.readStringUntil('\n');
  c.trim();
  if (c.length() == 0) return;
  if (c == "p") {
    moveTo(REST_DEG);  delay(500);
    moveTo(pressDeg);  delay(holdMs);
    moveTo(REST_DEG);  delay(500);   // keep the signal until the arm is back
    release();
  } else if (c == "r") release();
  else if (c == "?") show();
  else if (c.startsWith("s ")) { pressDeg = constrain((int)c.substring(2).toInt(), MIN_DEG, MAX_DEG); show(); }
  else if (c.startsWith("h ")) { holdMs = constrain((int)c.substring(2).toInt(), 50, 1000); show(); }
  else if (isDigit(c[0])) moveTo(c.toInt());
  else show();
}
