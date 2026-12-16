#pragma once
// SSD1306 128x64 faces. Only robot_state decides WHICH face is shown; this module only draws.
// A missing display never stops the robot: every call becomes a no-op.
#include <Arduino.h>

namespace display {

enum Expr { BOOT, IDLE, HAPPY, EXCITED, LISTENING, THINKING, SPEAKING, SLEEPING, SURPRISED, SHY, COLD, ALARM, ERROR, INFO, SLEEPY, HEATING, TARGET_OK, WIFI_CONNECTING, WIFI_OK, CURIOUS, CONTENT, ANGRY, SAD, WAKING };

bool begin();                       // scans 0x3C / 0x3D
bool ok();
uint8_t address();
void setExpr(Expr e);
void setCat(bool on);                // little cat ears + whiskers on every face
bool cat();
Expr expr();
bool spriteActive();                 // true while the current expression is drawn from imported bitmap art
void caption(const char* text, uint32_t ms = 3000);   // bottom line overlay
void update(uint32_t now);          // call from loop(); redraws at most ~10 fps
const char* exprName(Expr e);
}
