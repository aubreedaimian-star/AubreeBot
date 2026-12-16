# Hardware add-ons — options to decide together

Nothing here is needed for the current firmware. Ranked by "story value per £ and per hour of soldering".
GPIO 4 and 5 are free (reserved earlier for exactly this). I²C is shared on GPIO 2/1.

| # | Add-on | Pins | Why it matters for the story / marking | Effort |
|---|---|---|---|---|
| 1 | **Second SHT3X / SHT4x near the bed or heater** (I²C, other address 0x45) | I²C | Two-point sensing: heater-side vs bed-side temperature makes the heater verdict much faster and more certain (heater side rises in minutes). Strongest "environment" upgrade. | low |
| 2 | **Light sensor** (BH1750, I²C) | I²C | Knows if curtains/lights are on → "it's 7:30 and still dark, get up"; daylight-aware wake-up; sleep detection (lights off). | low |
| 3 | **mmWave presence sensor** (LD2410, UART) | GPIO 4/5 | Knows if she is *actually out of bed* → alarm stops only when she gets up; real "minutes to get up"; no heating an empty room. | medium |
| 4 | **CO₂ sensor** (SCD40, I²C) | I²C | Bedroom air quality overnight → "open a window" with real evidence. Classic Connected Environments metric. | low, ~£25 |
| 5 | Battery + charger (LiPo + TP4056 + divider to ADC) | GPIO 4 or 5 | Real battery level instead of none (firmware must not fake it). | medium |
| 6 | Cliff / ToF sensor (VL53L0X, I²C) | I²C | Only needed if it should ever move further than a few cm. | low |

Recommendation for the assessment: **#1 or #4** (pure environment sensing, I²C, 20 minutes of
soldering), then **#3** if time allows (it upgrades the alarm from "pressed a button" to "you are
actually up").

Decisions needed tomorrow: which add-on(s), budget, and the product name.
