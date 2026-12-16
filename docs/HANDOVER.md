# 项目交接：AI Desktop Companion Robot（更新于 2026-12-14 凌晨）

课程 CASA0016，主题 DIY Environmental Monitoring（系统要能"感知并做出反应"）。
**Crit：2026-12-16 12:00–13:00（Group 3，3 分钟讲，最多 5 分钟）。报告：2027-01-11 13:00（1500 词 + 公开 GitHub，GenAI 使用要声明）。**
导师反馈：项目核心是"智能暖气控制 + 闭环验证"，机器人只是交互界面。

## 1. 硬件与目录

| 部件 | 板子/串口 | 目录 |
|---|---|---|
| 机器人 | ESP32-S3 Zero，COM6 | `D:\CE014\CompanionRobotV6\firmware\CompanionRobot` |
| 暖气按压节点 | ESP32-S3 Zero，COM11（手机热点下 172.20.10.2） | HeaterNode 草图（舵机 SG90 GPIO4，DHT22 GPIO5，VL53L0X 临时 8/9） |
| 备份（不要动） | | `...\CompanionRobotV6_backup_20261213_before_sprites`、`..._20261213_before_v21`、`..._20261214_v21_stable_before_personality` |
| 旧版（不要改） | | `D:\CE014\V5`、`V6_alarm` |

Arduino：esp32 core 3.3.12，板子 ESP32S3 Dev Module，USB CDC On Boot = Enabled，分区 Huge APP，串口 115200（Both NL & CR）。输入串口命令请用单词，中文输入法会吞单个字母。
机器人引脚（`pins.h`，不要改）：I2C SDA=2 SCL=1（OLED 0x3C、SHT3X 0x44）；I2S BCLK=8 WS=7 DOUT=9 **DIN=3**（不要改回 4）；触摸=6；电机 13/12/11/10。

## 2. 已完成

**暖气闭环（项目核心）**
- 机器人通过 Wi-Fi 调用节点：`NODE_HOST` / `NODE_TOKEN`（写在机器人 `secrets.h`，必须和节点 `secrets.h` 的 NODE_TOKEN 一致）。
- 一次按压 = 暖气定时 +30 分钟；10 分钟冷却、每天 3 次；节点不可达/忙/不允许就拒绝，**不重试**。
- 202 只代表"按下去了"，不是"暖了"。只有节点 DHT22 测到散热器温度上升（`VERIFY_RISE_C` 2.0 °C，窗口 20 分钟）才算 `confirmed`。
- 已修的 bug：节点用旧的 `now` 导致下溢，按完立刻显示 `no_rise`。已重烧验证为 `watching`。
- 真机已验证：节点连热点、DHT22 读数、机器人 `node` 可达、机器人 `heater` 触发节点并收到 `[PRESS]`、手机打开机器人网页。

**网页控制台**（详见对话中的功能清单）：深色卡片界面、闹钟设置 bug 已修（轮询不再覆盖输入）、Mood 按钮。

**OLED 表情**
- 外部素材包 robot_oled_v21：25 个动画、108 帧 128×64 黑白位图，**逐字节使用**，未重绘/缩放/修改。PNG、素材自带的 `robot_faces.h`、编进固件的数据三方逐字节核对一致。
- 非阻塞播放（`millis()`）；idle 为"随机眨眼"模式（只改停留时间，不改像素）。
- 映射：撒娇→`shy`，害羞→`bashful`，sleep→`sleeping`，target_reached→`target_ok`，connecting→`wifi_connecting`，connected→`wifi_ok`，其余同名。`low_battery` / `charging` 已编入但**禁用**（没有电池/充电检测，不虚构状态）。
- `cold`、`alarm`、`error`、`info`、`boot` 没有新素材，仍是原来绘制的脸。猫耳模式保留为可选，默认关。

**Personality & Behaviour System（新，独立模块）**
- 规则见 `docs/PERSONALITY.md`。优先级、冷却、持续时间、上下文限制、自动恢复；`persona off` 即回到旧行为；网页手动表情始终优先。
- 串口：`persona`、`persona on|off`、`persona fire <face>`、`persona sim <wake|tap|snooze|praise|convo|fail|ok|cmd|pet|reset>`。

**测试（电脑上）：** 全部通过：固件单测 119、闹钟 30、近距离 43、节点客户端 22、精灵播放器 19、精灵管线 23、素材核对 392、行为引擎 144、行为联动 27、phrase 表检查；节点 25；全部固件源文件语法检查通过。运行：`bash tests/host/run_host_tests.sh`。

## 3. 没完成/没验证（诚实清单）

1. **最新固件还没成功烧进机器人。** 最后一次编译成功（2.14 MB，占分区 68%，内存 26%），上传失败：`Failed to connect to ESP32-S3: No serial data received`。处理：按住 BOOT、按一下 RST、松开 BOOT 进入下载模式；关掉串口监视器；重选 Port；换数据线；上传时只用 USB 供电。
2. **新表情和行为系统没在真机 OLED 上看过。** 要查：方向、像素、100 kHz I2C 下约 10 fps 的流畅度（idle 的 65/85 ms 眨眼帧可能显示偏晚）、`sprites` 应显示 25 个 clip、`persona` 应显示 ON。
3. **暖气"真的升温"没在真实散热器上验证过。** 需要节点 DHT22 在室温下作基线（散热器冷的时候），再开暖气观察 20 分钟；也可以先用热水杯/手捂测 `confirmed`。早先基线 63 °C 是因为传感器靠近热源。
4. 机器人自己的 SHT3X 读数偏高 1–2 °C（自热）；机器人侧的"升温观察"还在用这个偏高的数，**待改为用节点温度**。
5. VL53L0X 还没焊到机器人（`[PROX] ERROR: VL53L0X library not installed`），没有避障。机器人**不允许自主长距离移动**。
6. 网页还没有行为系统开关/测试按钮、中文按钮名；`/pet` 手机小应用还是旧样式；`docs/WEB_API.md` 音量上限应由 85 改成 55。
7. 后端对话测试、真机语音/触摸/闹钟/蓝牙回归测试没重新跑（本次只改了表情渲染和行为层）。
8. 外壳：舵机支架（STEP/STL 已给）、DHT22 小盒、主盒尺寸还没定；光照传感器未决定。
9. 暖气计时器上有 3 个灯亮，需要先看暖气手册再决定怎么取消/复位后再让舵机按。

## 4. 安全规则（一直有效）

- 默认**禁止自动暖气控制**（`heat control` 默认关，自动预热 `heat on` 保持关）；没有可靠状态确认之前不允许无人值守控制。
- 不盲目重试按压（会改变定时时长）。
- 不允许通过软件虚构电池电量，也不虚构传感器数据。
- API Key 只在后端 `.env`；不要把 Wi-Fi 密码、NODE_TOKEN、DEVICE_TOKEN、WEB_PASSWORD 贴到聊天或 GitHub。网页现在是 HTTP，仅限可信局域网，密码至少 8 位。
- **强烈建议更换已经在聊天里暴露过的口令：** NODE_TOKEN（同时也用作 DEVICE_TOKEN）、热点密码、网页密码。
- 不要发布到 GitHub/LinkedIn（只准备草稿）。

## 5. 现场演示准备

- 网络：iPhone 2.4 GHz 热点（打开"最大兼容性"），保持热点页面开着并充电；机器人 `WIFI_SSID` 把热点放第一；`BACKEND_HOST` 必须为空字符串 `""` 才能走 UDP 发现，后端电脑要在同一热点。学校网络 CE-Hub-Student 可能隔离设备或屏蔽 mDNS。
- 网页：`http://机器人IP/`，用户名 `companion`，密码是你在 `secrets.h` 设的 `WEB_PASSWORD`。
- 3 分钟讲稿结构（建议）：问题 → 传感器 + 闭环（按下、20 分钟后用温度验证，不信"按了就热了"）→ 机器人作为界面 → 诚实的局限 → 致谢和 AI 使用声明。准备备用视频。

## 6. 建议接下来的顺序

1. 烧录成功（见 3.1），串口 `sprites`、`persona`。
2. 真机逐项看表情：`persona fire <face>`、Mood 按钮、触摸、闹钟小睡、idle 观察 5 分钟。
3. 回归：语音、触摸、闹钟、蓝牙、`node`、`heater`。
4. 暖气真实验证（节点基线 → 按一次 → 20 分钟）。
5. 升级网页和 `/pet`（行为开关、中文名、风格统一），再改机器人升温观察改用节点温度。
6. 准备 crit 材料；之后报告、GitHub、AI 使用声明、Harvard 引用。
