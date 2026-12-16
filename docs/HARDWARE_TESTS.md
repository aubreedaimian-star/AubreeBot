# 硬件测试清单（需要你在实物上执行）

串口监视器：**115200 波特，行尾选 Newline（换行）**。每一项都写了要输入的命令和**预期输出**。
请把实际串口输出复制回来，我才能判断，不要只说“好了”。

## 0. 编译与烧录
- 运行 `tools\compile.bat`（或 Arduino IDE：开发板 ESP32S3 Dev Module，USB CDC On Boot=Enabled，Flash 4MB，PSRAM Disabled，**Partition Scheme = Huge APP (3MB No OTA)**）。
- 预期：`Sketch uses ... bytes` 和 `Global variables use ... bytes`，没有 `error`。把 `logs\compile.txt` 发我，Flash/RAM 报告就是从这里来的。

## 1. 开机
预期（顺序大致如此）：
```
=== Companion companion-v6.0.0 ===
[BOOT] reset reason: POWERON
Dashboard IP: 192.168.x.x             （有 Wi-Fi 时）
```
OLED 出现开机脸，约 2 秒后变成待机眨眼脸。如果复位原因是 `BROWNOUT`，是供电问题。

## 2. I2C 与状态
命令 `i2c scan` → `[I2C] 2 device(s) on SDA=GPIO2 SCL=GPIO1 ...`，至少 `0x3C`/`0x3D`（OLED）和 `0x44`/`0x45`（SHT3X）。
命令 `status` → `[STATUS] OLED OK | audio OK | SHT3X OK 21.43 C 45.2 %RH (age 3s)`。温度数值应接近室温；用手捂住传感器 30 秒后再 `status`，温度应上升。

## 3. 电机（P0：单侧电机问题）
**先把机器人架空，轮子离开桌面。** 命令 `motor test`，共 6 步，每步 1 秒：
```
[TEST] step 1/6: A forward for 1000 ms
[MOTOR] commanded A=+1 B=+0 | pads IN1(GPIO13)=1 IN2(GPIO12)=0 IN3(GPIO11)=0 IN4(GPIO10)=0 | inv A=0 B=0
...
[TEST] step 5/6: both forward for 1000 ms
[MOTOR] commanded A=+1 B=+1 | pads IN1(GPIO13)=1 IN2(GPIO12)=0 IN3(GPIO11)=1 IN4(GPIO10)=0 | ...
```
请告诉我每一步**哪个轮子转、方向如何**。判断：
- 某步 pad 显示 1 但对应电机不转 → 软件已经输出，问题在驱动板通道、电机线、焊点或供电。
- 单独 A、单独 B 都能转，但第 5/6 步只转一个 → 供电不足（步进时量 5 V 是否下降）。
- 第 5、6 步两个都转 → P0 已修复。
方向反了：`motor invert a on`（或 b）。随时 `x` 或 `stop` 急停。

## 4. 麦克风（GPIO3）
命令 `mic test`：先安静 2 秒，再说话。预期说话时 `level` 和 `####` 条明显变长，结束打印 `[MIC] OK: signal on the configured slot`。
如果打印 `signal is on the OTHER slot` → 把 `config.h` 的 `MIC_SLOT` 改成另一个值。`FAIL: no signal` → 查 SD=GPIO3、SCK=8、WS=7、L/R 接地。

## 5. 喇叭
命令 `speaker test` → 三声 440/880/1760 Hz，然后 2 秒静音。预期 `[SPK] done. partialWrites=0 writeTimeouts=0`。静音时如果有明显嘶嘶声或爆音请告诉我。
录音回放：`r`（说 2 秒）→ `p` 回放，应能听清自己的声音。

## 6. 触摸（GPIO6）
命令 `touch test`（10 秒）：轻点、连点 3 下、长按 1 秒以上。预期依次出现 `[TOUCH] event TAP`、`MULTI_TAP`、`LONG_PRESS`。
如果没碰时显示 `pressed`，说明是低电平有效：把 `config.h` 的 `TOUCH_ACTIVE_HIGH` 改为 0。

## 7. Wi-Fi、时间、网页
`wifi status` → `[WIFI] time synced, backend 192.168.x.x:8000`（`NOT synced` 表示没拿到网络时间，闹钟不可靠）。浏览器打开 `Dashboard IP`，输入用户名 `companion` 和 `WEB_PASSWORD`。确认温湿度、闹钟、事件日志显示正常，按 STOP 能停电机。

## 8. 闹钟（架空机器人，响铃时会晃）
`alarmtest` → 马上响铃 + ALARM 脸 + 晃动，喊 "Aubree! Aubree! Time to wake up!"，之后提示音和喊名字交替。
- 点一下触摸 = 贪睡：`[ALARM] snoozed for 5 min (1 of 2)`，屏幕 `Snooze 5m, 1 left`。
- 再响时音量 +15%，台词变成 "your bed is not your boyfriend"；第二次贪睡后再响 +30%，"Last chance... or it'll be dark again!"
- 第三次点：`[ALARM] snooze refused: limit of 2 reached, get up!`，说 "Nope. No more snoozes."，继续响。
- 长按 1 秒 = 停止，音量恢复，说 "Wow, you're actually up."
- 快速测试时可以先 `vol 30` 降低基础音量，或在 `config.h` 把 `SNOOZE_DEFAULT_MIN` 临时改成 1（网页设置也可以改贪睡分钟数 1-30）。
`alarm 07:30` → 设置；`alarmoff` 关闭。重启后 `status` 应保留闹钟设置。

## 9. SwitchBot（先不要接暖气，或者让 Bot 按空气）
`bot scan` → 列出 `is_bot=1` 的设备；`bot save <MAC>`；`bot connect` → 连接成功后断开，不按。
`heat control on` → `bot press` → 预期 `[BOT] last press: PHYSICAL_STATE_UNKNOWN ack=1 response=ok`，Bot 实际按一下。
第二次立即 `bot press` → 应被拒绝（10 分钟冷却）。`heat control off` 后再按 → 应拒绝。

## 10. 语音（需要后端运行，见 README）
`voice test` → `[VOICE] Wi-Fi ok, backend 192.168.x.x:8000`，然后 `[VOICE] requested TTS from backend, listen...`，应听到一句英文测试语音。长按触摸或命令 `voice`，说一句英文。预期屏幕依次 LISTENING → THINKING → SPEAKING，听到回答。
再试：“What's the temperature?”（应读真实温度）、“Set an alarm for seven fifteen”（网页闹钟应变成 07:15）、“Turn on the heating”（应先问你确认）。

## 11. 完整演示
`demo full`，约 2 分钟，流程见 `DEMO_GUIDE.md`。任何时候 `x` 中止。

## 12. 环境感知（新）：舒适度、趋势、问你要不要开暖气
不用真的冷：把目标温度调高，让机器人“觉得”冷。
1. 串口：`heat control on`，`target 26`（房间 ~20 °C 时就会判为 cold）。
2. 等约 2–3 分钟（舒适度有 2 分钟防抖），不要碰机器人，但也别让它睡着（3 分钟无互动会睡；睡着时不会说话，点一下唤醒）。
3. 预期串口：`[INSIGHT] room is now cold (20.x C, target 26.0)`；机器人 IDLE 时说 “Aubree, it's freezing. Double-tap me and I'll turn the heater on.”，屏幕 `20.x C - double-tap: heat`，抖一下。
4. **20 秒内连点 3 下** = 同意 → `[HEAT] press requested ...`，说 “Button pressed. Now let's see if the heater agrees.”（测试时让 Bot 按空气，或者真的按暖气）。不点 = 什么都不会按。
5. `insight` 命令打印：comfort / humidity / trend / heater check / bond。
6. 测完：`target 20`（或你平时的值）。

## 13. 暖气闭环确认（新，需要真实暖气，最长 30 分钟）
1. 房间偏冷时用第 12 步（或 `heater`）按一次暖气。
2. 预期：`[INSIGHT] heater watch started at 18.xx C (Bot acknowledged)`。
3. 30 分钟内升温 ≥0.5 °C → `[INSIGHT] heater verdict: confirmed (...)`，机器人空闲时说 “Room's warming up. The heater works. You're welcome.”；没升温 → `no_rise`，说 “It's not getting warmer. I think the heater is off. Go check, Aubree.”；降温 → `fell`。
4. 确认加热 ≥1 小时后，温度从峰值回落 ≥0.4 °C → `room cooling again ... heater timer probably ended`，说 “The heater just gave up. Two hours, as usual.”
5. 网页 Room 卡片的 “Heater check” 和 `GET /api/insight` 同步显示。所有结论都标注 inferred（推断），不是测量。

## 14. 起床记录（新，需要 Wi-Fi 时间）
`alarmtest` 不会被记录（测试铃不算早晨）。用真闹钟：
1. `alarm HH:MM`，设成 2 分钟后。
2. 响铃后点一下（贪睡），等 5 分钟再响，长按 1 秒起床。
3. 预期屏幕：`Up in 5 min, 1 snooze`；串口 `wakelog` 打印这一条；`GET /api/wakelog` 返回同样数据（保存在 NVS，重启不丢，最多 7 天）。
4. 测完 `alarm 07:30`（或你的起床时间）。

## 15. 手机宠物页（新）
1. 手机和机器人连同一个 Wi-Fi。串口 `wifi status` 看机器人 IP。
2. 手机浏览器打开 `http://<机器人IP>/pet`，输入网页用户名 `companion` 和你的 WEB_PASSWORD。
3. iPhone：Safari → 分享 → 添加到主屏幕；安卓 Chrome：菜单 → 添加到主屏幕。图标是像素小机器人。
4. 预期：右上角显示 `online`；温湿度和机器人屏幕一致；点 **Pet**：机器人开心脸 + “That tickles!”（只在空闲时出声，不会动电机），爱心 +4。
5. “Room today”刚开机时显示最近 2 小时（每分钟一个点），运行超过 30 分钟后切到 24 小时曲线（每 10 分钟一个点，重启会清空）。
6. 未测试：iPhone 主屏幕模式下 Basic 认证是否每次都要求重新输入密码。
