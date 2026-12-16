#pragma once
// Scripted (offline) sounds. These are pre-recorded phrases triggered by touch, alarm and
// state changes. They are NOT offline speech understanding - the robot does not understand
// language without the backend.
#include <Arduino.h>

namespace sounds {

enum Phrase {
  HELLO,        // "Hello! Nice to see you."
  MORNING,      // alarm stopped
  LOVE,         // "I love you too!"
  TICKLE,       // "That tickles!"
  DREAMS,       // "Sweet dreams!"
  COLD,         // "It's getting cold in here."
  WAKE_UP,      // "Aubree! Time to wake up!" (first ring)
  SNOOZE,       // tap = snooze
  NO_CONNECT,   // "I can't connect right now."
  NAME_CALL,    // "Aubree! Aubree! Aubreeee!"
  WAKE_UP_2,    // after the 1st snooze
  WAKE_UP_3,    // after the 2nd snooze (last chance)
  NO_SNOOZE,    // tap refused: snooze limit reached
  HEAT_ASK,
  HEAT_PRESSED,
  HEAT_OK,
  HEAT_FAIL,
  HEAT_ENDED,
  TOO_HOT,
  TOO_DRY,
  TOO_DAMP,
  LONELY,
  PET_MORE,
  PHRASE_COUNT
};

enum Chirp { BEEP, HAPPY, EXCITED, LISTEN, LISTEN_DONE, ERROR, ALARM, SLEEP, WAKE, SHY, SURPRISE, MELODY, CHIRP_COUNT };

void phrase(Phrase p);            // recorded voice if compiled in, otherwise a matching chirp
void chirp(Chirp c);
const char* text(Phrase p);
bool voiceClipsCompiled();         // true when phrases_audio.h was generated
}
