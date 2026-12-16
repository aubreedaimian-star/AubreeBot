# Personality & Behaviour System

An independent layer (`personality_logic.h` pure rules, `personality.h/.cpp` glue). It links the delivered bitmap faces
to REAL events. It never draws or edits a pixel, and it never touches motors, audio, the heater control loop, the
network protocol, the voice pipeline or any GPIO. `persona off` (serial) switches it off: the robot then behaves as before.
The web Mood buttons keep working and always win over it.

## Triggers

| Face | Trigger (real event) | Allowed while | Show / cooldown |
|---|---|---|---|
| gentle | after waking; after a finished conversation; random while idle | idle | 2.5 s / 20 s |
| mischievous | 3 touches within 5 s; rare random while idle (10 % of idle actions) | idle, happy | 2.2 s / 60 s |
| annoyed | 3rd snooze press in one alarm episode (the alarm refuses it) | alarm, idle, snoozed | 2.5 s / 15 s |
| angry (playful) | 2nd snooze press in one alarm episode | alarm, idle, snoozed | 2.2 s / 30 s |
| bashful | affection words in what the owner said (checked locally, not stored); phone Pet button | idle, happy | 2.5 s / 20 s |
| curious | real temperature/humidity change vs. a slow room baseline; a new web/AI move command; random look-around while idle | idle | 1.6 s / 12 s |
| content | 6 touches within 20 s (stroking); alarm stopped with at most 1 snooze; after a real "radiator is warming" confirmation | idle, happy | 3 s / 25 s |
| sad | a real task failed: voice backend unreachable, heater press refused, heater verified NOT warming (with a hint caption) | idle, happy, error | 3.5 s / 8 s |
| heating | unchanged: only when the heater node's own verdict is `confirmed` | - | 15 s |
| low_battery, charging | never shown (no battery / charger hardware) | - | - |

Note: `ALARM_MAX_SNOOZES` is 2, so a "third snooze" is the third press, which the alarm refuses. The personality counts presses itself.

## Conflict rules

* priority: sad 5 > annoyed/angry 4 > bashful/curious(event) 3 > mischievous/content 2 > gentle/random 1. A running overlay is replaced only by a higher priority.
* context: nothing appears during boot, a voice turn, a manual web face, the heater verdict face or the info screen.
* every overlay ends by itself (non-blocking) and hands back the state's own face; any state change cancels it.
* idle life: next action after 25-65 s (random), never periodic. Blink: the idle clip is a `jitter` clip, the three open-eye frames are held 50-220 % of their designed time at random, blink frames keep their designed duration. Pixels are the delivered art.

## Serial commands (hardware test)

```
persona                      status
persona on | persona off
persona fire <face>          show one face now (ignores cooldown, still respects context)
persona sim <wake|tap|snooze|praise|convo|fail|ok|cmd|pet|reset>   same code path as the real event
```
