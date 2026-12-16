#pragma once
// Personality & Behaviour System: links the bitmap faces to REAL interaction events.
// An independent layer on top of robot_state: robot_state reports what really happened (touch, snooze, a finished
// conversation, a failed task ...); this module decides whether a face (gentle, mischievous, annoyed, bashful, curious,
// content, angry, sad) is shown for a moment. It never changes motors, audio, the heater, the network or any pin.
// Rules and timings live in personality_logic.h (unit-tested). personality::setEnabled(false) = old behaviour exactly.
#include <Arduino.h>
#include "personality_logic.h"

namespace personality {

enum Event {
  EV_WAKE,          // woken up (touch / greeting).           value = ms of the happy face that follows
  EV_CONVO_END,     // a voice turn finished OK.              text = what the owner said (checked locally for affection)
  EV_TAP,           // one touch (tap / multi-tap)
  EV_SNOOZE,        // the owner pressed snooze (or tried to)
  EV_ALARM_RESET,   // a new alarm episode starts / ends: forget the snooze press count
  EV_GOT_UP,        // alarm ended because the owner got up.  value = snoozes used
  EV_TASK_FAILED,   // a REAL task failed.                    text = hint shown on the OLED, value = ms
  EV_TASK_OK,       // a REAL task finished well (e.g. the node confirmed the radiator is warming). value = delay ms
  EV_COMMAND,       // a new command arrived (web / AI move)
  EV_PET_APP        // phone "Pet" button
};

void begin();
void setEnabled(bool on);
bool enabled();
bool active();
void setIdleLife(bool on);                                 // random glances/smiles while idle (events are unaffected)
void cancel();                                             // the display belongs to someone else now
void event(Event e, persona::Ctx c, uint32_t now, const char* text = nullptr, uint32_t value = 0);
bool update(uint32_t now, persona::Ctx c);                 // loop(); true = give the display back (show the state's own face)
bool fire(const char* faceName, persona::Ctx c, uint32_t now, String& err);   // serial/hardware test: bypasses cooldown, not context
void printTo(Print& out, uint32_t now);
}
