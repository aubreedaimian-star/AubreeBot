#pragma once
// The robot's single "brain": the only module that decides which face, sound and motion run.
// Priority: emergency stop / hardware fault > alarm > user interaction > voice conversation
//           > environment notification > idle animation
#include <Arduino.h>
#include "touch.h"

namespace robot {

enum State { BOOTING, IDLE, HAPPY, LISTENING, THINKING, SPEAKING, SLEEPING, SURPRISED, SHY, COLD, ALARM, ERROR };

void begin();
void update(uint32_t now);
void onTouch(touch::Event e);

void emergencyStop(const char* source);     // highest priority: motors, audio, voice, alarm ringing
void remoteWake();
void wake();
void sleep();
void happy(bool withMotion);
void petFromApp();               // phone "Pet" button: bond + a happy face, never motors
void excited();
bool startVoice();
void showError(const char* caption, uint32_t ms = 3000);

// validated requests from web / AI tools. Return false and fill err when refused.
bool setExpression(const char* name, String& err);
bool move(const char* direction, uint32_t durationMs, String& err);
bool askHeatNow(String& err);   // serial `ask heat`: ask now (ignores quiet hours and the 90 min gap); the press still needs two taps + every heater:: check

// personality layer test hooks (serial `persona ...`); they use the same event path as real events
bool personaFire(const char* face, String& err);
void personaSim(const char* what, String& out);
void personaPrint(Print& out);
State state();
const char* stateName(State s);
uint32_t lastInteractionMs();
}
