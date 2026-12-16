# Api Mapping

The browser polls GET /api/v1/robot/status every five seconds. The independent adapter polls robot /api/status, /api/day, /api/wakelog and /api/events about every 15 seconds. The plot uses distinct observed snapshots retained in this browser, up to 5760 entries. Export timestamps are poll times. Missing readings stay empty. Overnight means use browser local time and the available records only.

environment.valid/temperature/humidity/age_s describe SHT3X. node.configured/reachable/age_s/radiator_valid/radiator_c/verdict/max_rise_c/press_allowed/last_press_http describe DHT22 evidence and request status. The robot omits node baseline and elapsed time. Live fields show dashes. The separate authenticated node /status has more data and is not contacted by the browser. Room insight.heater_check is ignored.

POST /api/v1/heating/request → fresh robot /api/status → one /api/bot/press. A UUID is persisted before dispatch. A 600 s local hold also covers uncertain outcomes. Firmware remains authoritative. Alarm, cancel, stop and snooze map to /api/alarm and its corresponding subpaths. Voice uses /api/say for text to speech. The demonstration server has no write handlers.


## Studio additions
Optional server GET /status uses the heater node’s X-Device-Token. A valid matching radiator temperature, verdict, peak, 2 °C threshold, 1200 s window and plausible baseline are required. verify.baseline_c and press.since_last_s supply evidence when available. Elapsed is time since press, not time to confirmation. Missing or conflicting optional data leave these fields blank. The original robot snapshot remains authoritative. There is no shared transaction ID.

The physical pet action in Settings calls POST /api/v1/robot/pet then /api/pet. Screen taps are local. Settings reads bot.ble_ready, voice.phase, voice.backend_reachable and proximity.available. The firmware keeps its BLE implementation. This web heating path requires a configured node. Voice Ask uses a separate opt-in tool-free backend, Speak uses /api/say. Device logs in Diary use first receipt time.