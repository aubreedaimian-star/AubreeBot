# LinkedIn post — DRAFT (not posted)

Fill in the bracketed numbers only with real measurements.

---

Every winter morning I lost the same fight — not with my alarm, with my room. 🥶

My heater's timer runs for two hours max, so it's off long before I wake up. And my phone alarm is
one swipe from silence. Two problems: one about the environment, one about me.

For my UCL Connected Environments project I built **Companion**, a small desk robot that fixes both:

🔥 It presses my heater's button before the alarm (SwitchBot over Bluetooth) — and then *checks the
room actually warmed up*. A button-pusher only knows "I pressed". A thermometer knows if it worked.
From one SHT3X sensor it infers whether the heater is on, off, or whether its 2-hour timer has run out.

⏰ Its alarm allows two snoozes. Each round is louder and ruder. After that: "Nope. No more snoozes."

📈 It logs every morning: minutes to get up, snoozes, room temperature at ring vs at get-up.
[In N mornings: X min average with preheat vs Y min without.]

🤖 It has a face, small motor gestures, real voice conversation (speech-to-text → GPT-4o-mini with
tool calls → TTS), and a Tamagotchi-style bond meter — ignore it and it gets sarcastic.

Built on an ESP32-S3 with Arduino, a FastAPI backend, and a lot of unit tests. Safety first: heating
is off by default, every press is rate-limited, and the AI can only claim what the sensors support.

Code: [GitHub link]

#IoT #ESP32 #ConnectedEnvironments #UCL #CASA #SmartHome #Robotics
