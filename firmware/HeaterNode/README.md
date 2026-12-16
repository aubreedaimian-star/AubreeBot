# Heater press node (DIY "SwitchBot" with closed-loop verification)

Second ESP32-S3 Zero + SG90 servo + DHT22 (AM2302 module). It presses the BOOST button of a wall countdown timer
(Secure SIR 021) once, then checks with a DHT22 next to the radiator that the heater really warmed the air up.
The mains unit is never opened. Status: firmware written, host-tested (logic only), **not yet run on hardware**.

## v0.3 · 本地监测与复核

- 默认 robot 允许机器人发起人工请求和自动预热，manual 只允许人工请求，local 只监测并允许人工确认续热。模式保存在 NVS。机器人使用 POST /api/node/mode，节点接口为受令牌保护的 POST /mode?mode=local（也可选 manual 或 robot）。
- 每 3 秒采样，最近 5 个样本取中位数。至少 3 个新样本才能使用。GET /history 返回内存中最近 180 个分钟样本及距当前秒数。断电后历史清空。温度过期 30 秒会重建趋势窗口。过去 3 个完整分钟连续同向变化且平均速率超过 0.09 °C/min 时判为升温或降温。每分钟变化小于 0.16 °C 且平均变化率绝对值小于 0.05 °C/min 时判为稳定。
- 已验出升温、满 20 分钟、持续降温且较峰值回落至少 1 °C 时提示 REHEAT_NEEDED。这些是待实测参数。不会自动按压。确认实体定时器已关闭且确需供暖后，才可用机器人提交 source=reheat-confirm 或在节点串口输入 confirm-off，结果仍需等待验证。定时器未关闭时不要提交。当前没有可靠的档位反馈。
- 节点保留最近 8 个动作编号用于去重，并按从首次请求开始的 24 小时窗口限制 3 次。重启后保守地从启动时重新计时。自动请求还要距上一动作至少 120 分钟。最近动作时间仅在网络授时时返回 Unix 秒，其他情况为 null。重启只恢复动作记录、基线、最近持久化峰值、最终验证结果及复核状态。中途掉电的观察记为 no_data。

## 网络联调

- 本地已有 secrets.h 时请保留。只给暖气节点上传 HeaterNode.ino，硬件引脚和舵机角度未改。选 ESP32S3 Dev Module，USB CDC On Boot Enabled。上传前确认节点端口，先让舵机臂脱离暖气按钮。不要用机器人的 COM6。
- 两块板需要加入同一外部 Wi-Fi 或手机热点，且网络允许设备互访和 mDNS。手机可连接 AubreeBOT 打开 http://192.168.4.1/ 控制机器人。若手机本身提供热点，请保持共享开启，并从该热点侧使用机器人的 Dashboard IP。机器人 6.2 需要外部 Wi-Fi 在线才轮询节点。只开 AubreeBOT 无法完成暖气联动。
- 节点启动优先主网络，连接超时约 15 秒后尝试备用网络。若有两组不同网络且 90 秒未收到已认证请求，在非观察期尝试另一组。换网或换地址后重新发布 heater-node.local。机器人仍是控制入口，网页不保存节点令牌。
- 在 115200 串口输入 status，先确认 profile、mdns、storage_ok、radiator.valid 和 last_auth_s。last_auth_s 表示最近一次认证请求距今秒数，空值表示尚未收到。机器人通常每 5 秒查询。网页 Heating 应显示 Online 和有效读数。若仍断开，核对两板 IP、网络隔离和 mDNS。节点编译通过不能证明硬件已在线。
- 温度无效、存储异常、舵机忙或仍在观察时拒绝按压。按压前写入 NVS 锁，锁定期内重启会从启动时再锁 20 分钟。POST 不会自动重试，HTTP 202 仅表示开始执行。20 分钟内相对基线至少升高 2 °C 才返回 confirmed。窗口结束时缺少有效读数返回 no_data，有读数但未达标返回 no_rise。DHT22 测的是暖气旁空气，不能证明定时器档位。
- serial press 仅用于受监督调试，不经过机器人每日限制。日常控制走机器人，首次联调先只读，不发送 press、angle 或 rest。

## Safety rules built in
- One press per `PRESS_LOCKOUT_MS` (10 min). No automatic retry: a second press can change or cancel the timer
  (30 min -> 90 min -> 120 min -> off). A separate 20-minute observation lock applies even after an early rise.
- Presses need `X-Device-Token` (set `NODE_TOKEN` >= 12 chars in `secrets.h`). Empty token = presses refused.
- Servo is released (pin floating) at boot and after every press; angles are clamped to 30..150 deg.
- If the DHT22 has no fresh reading the verdict is `no_data`, never a guess.
- The verdict is *inferred* from radiator temperature. The timer's own red LEDs are not read (planned: LDRs).

## Wiring (separate board from the robot; GPIO numbers are this board's)
| Part | Wire | Board pin |
|---|---|---|
| SG90 | red | 5V |
| SG90 | brown | GND |
| SG90 | orange/yellow | GPIO4 |
| DHT22 module | VCC | 3V3 |
| DHT22 module | GND | GND |
| DHT22 module | DAT | GPIO5 (the 3-pin module already has a pull-up; a bare 4-pin chip needs 4.7-10 kOhm to 3V3) |
Add 470-1000 uF electrolytic (+ to 5V, stripe to GND) and 100 nF across the servo supply, close to the servo.
Lesson from the robot: starting motors from a weak supply caused brownout resets.

## Build
1. Only if secrets.h is absent, copy `secrets.example.h` to `secrets.h`; type your Wi-Fi and a token yourself (never paste them in chat/GitHub).
2. Arduino IDE: board *ESP32S3 Dev Module*, USB CDC On Boot *Enabled*, core esp32 3.3.x. No extra libraries.
3. Upload, open serial 115200 (Newline).

## Calibrate (before it ever touches the timer)
1. Mount the servo so the arm can reach the BOOST button. Keep fingers clear.
2. `angle 90`, then `angle 80`, `angle 70`... in small steps until the arm just touches the button; note it.
3. Bench-tested on the real SIR 021: rest 90 (= 1500 us), press 135 (= centre +45), hold 200 ms. If your mounting differs, re-tune `SERVO_PRESS_DEG` and re-upload. `release` when done.
4. Fix the DHT22 5-10 cm above or beside the radiator, in the warm air stream but not touching the hot surface and not in front of a vent. DHT22 reads air, so it reacts in minutes, not seconds. Serial `status`: `radiator.valid` must be true.
5. `press` once. Expect: arm moves, holds 150 ms, returns, `[PRESS] arm back at rest`. Check the timer LED lit.
6. Watch `[VERIFY]` lines. Tune `VERIFY_RISE_C` / `VERIFY_WINDOW_MS` from a real warm-up, and write down the numbers.

## API (header `X-Device-Token: <token>`)
| Call | Result |
|---|---|
| `GET /health` | `{"ok":true}` (no token, discovery only) |
| `GET /status` | radiator temp, press lockout, verify verdict (`none|watching|confirmed|no_rise|no_data`) |
| `POST /press` | 202 started, 409 refused (locked / busy / no baseline / verifying / hardware fault), 401/503 auth |

## Tests
`g++ -std=c++17 -o /tmp/t tests/host_node/test_node.cpp && /tmp/t` for checks (CRC, DHT22 frame decoding and checksum, plus the
85.0 C power-on value, servo maths, lockout incl. millis wrap, verdict logic). Hardware behaviour is NOT covered.

## Not done yet
LDR LED readout and real calibration data.
Credit: servo-pusher concept follows open-source button pushers (e.g. the Printables "Button pusher"); check licence before reusing any model.

## Enclosure (draft v0.2)
Slip-on cap for the 87 x 85 x 20 mm faceplate, built by `tools/enclosure/build_cap.py` (CadQuery, `pip install cadquery`):
`python tools/enclosure/build_cap.py enclosure` writes STEP + STL for `sir021_fit_ring` (print this first), `sir021_cap`, `sir021_arm`.
Import the STEP files into Fusion to inspect or edit. The script checks that the cap does not collide with the plate, BOOST
button, LED positions, servo body, or the arm at rest / half / pressing (all 0 mm3), and that the fingertip lands on the button top.
The OpenSCAD draft `enclosure/sir021_cap.scad` is superseded by the script and is not checked.
**Not printed yet.** Numbers marked (EST) in the script (button position/height/diameter, LED positions, plate corner radius)
come from a photo: measure with calipers, edit, rebuild. Servo swing needed with the defaults: about 11.5 deg; tune on hardware with `angle <deg>`.

