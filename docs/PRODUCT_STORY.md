# Product story

The narrative for the CASA0014 presentation, the video and the LinkedIn post. One line of argument:
**pain point → exploration → fusion → innovation → proof.**

## 1. Pain point (personal, specific, a bit funny)

> "Every winter morning I lose the same fight. Not with my alarm — with my room."

- My heater has a timer button. It runs for **two hours at most**. If I turn it on at night it is
  off long before I wake up. Morning = cold room = I stay in bed.
- My phone alarm is **one swipe** from silence. I snooze in my sleep and don't remember doing it.

Two causes. One is the **environment**, one is **behaviour**. Every product I found solves one.

## 2. Exploration (what exists, why it isn't enough)

| Thing I tried / looked at | What it does | What's missing |
|---|---|---|
| Phone alarm | rings | too easy to dismiss, knows nothing about the room |
| "Run-away" / puzzle alarms | hard to dismiss | still a cold room |
| Smart plug / SwitchBot on the heater | presses a button on a schedule | **blind**: says "pressed", not "warm"; a press can even switch it off |
| Smart thermostat | closed loop | needs a compatible heater, a landlord, money |
| Desk robots / Tamagotchi | cute, emotional | don't *do* anything for you |

Insight: the room sensor and the actuator already exist on cheap hardware — nobody closes the loop
between them, and nobody puts it in something you actually want to listen to at 7 a.m.

## 3. Fusion (one object, two jobs)

- **Environment**: SHT3X + SwitchBot → preheat before the alarm, *then verify with the room itself*.
- **Behaviour**: a character on the desk you can't swipe away — snooze limit, escalation, name-calling.
- **Character**: Tamagotchi's bond (it remembers being ignored), Aibo's body (face, gestures, voice).

## 4. Innovation (the one-slide technical idea)

**A virtual heater-state sensor from one thermometer.**
After every press the robot watches the temperature: a rise of ≥ 0.5 °C within 30 min confirms
heating; no rise or a fall means the heater is probably off; once confirmed, a turn-down from the
peak after ≥ 1 h means the 2-hour timer ran out. The robot *talks* about it ("The heater just gave up.
Two hours, as usual.") and the AI is only allowed to repeat what the sensor supports.

Supporting ideas:
- Comfort relative to the user's own target, with hysteresis (no flip-flopping at the threshold).
- Robot **offers** heating; a double-tap is consent. No unattended heating by default.
- Wake-up log turns the alarm into data: minutes-to-get-up, snoozes, room temperature at ring vs at
  get-up, preheat yes/no → the evidence for "warm room = earlier get-up" (or not!).

## 5. Proof (what to show — only real data)

1. Dashboard trend chart on a real morning: preheat press → temperature curve → "confirmed".
2. Wake-up log over a week: mornings with preheat vs without. **Collect this before the deadline**;
   don't invent it. Even 5 mornings make a strong slide.
3. Live demo: `demo full` on stage (alarm, snooze refused, voice question about the room).

## Grading lens (Connected Environments)

Martin cares about **sensing the environment**, so lead with the loop, not the cuteness:
sense (SHT3X, 60 s history) → understand (comfort, trend, heater verdict) → decide (ask / remark /
log) → act (SwitchBot, voice, face) → **verify** (sensor again). The robot is the interface.

## Name ideas (decide tomorrow)

"Companion" is a placeholder. Options that fit the story: **Toasty**, **Ember**, **Nudge**, **Rise**.
