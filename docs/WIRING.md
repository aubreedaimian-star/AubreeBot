# 接线与 GPIO 表（ESP32-S3 Zero）

> 所有 GPIO 定义只在 `firmware/CompanionRobot/pins.h` 一处。**不要随意改 GPIO**。
> 麦克风数据脚是 **GPIO3**（实际接线），不要改回 GPIO4。GPIO4、GPIO5 保留不用。

| 功能 | 模块引脚 | ESP32-S3 GPIO | 备注 |
|---|---|---|---|
| I2C SDA | OLED SDA、SHT3X SDA | **2** | 100 kHz，共用总线 |
| I2C SCL | OLED SCL、SHT3X SCL | **1** | |
| I2S BCLK | INMP441 SCK + MAX98357A BCLK | **8** | 麦克风和功放共用时钟 |
| I2S WS/LRCLK | INMP441 WS + MAX98357A LRC | **7** | |
| I2S DOUT | MAX98357A DIN | **9** | |
| I2S DIN | INMP441 SD | **3** | |
| 触摸 | HW-139 SIG | **6** | 默认高电平=按下（`TOUCH_ACTIVE_HIGH 1`） |
| 电机 IN1 | 驱动板 IN1（电机 A） | **13** | M1A |
| 电机 IN2 | 驱动板 IN2（电机 A） | **12** | M1B |
| 电机 IN3 | 驱动板 IN3（电机 B） | **11** | M2A |
| 电机 IN4 | 驱动板 IN4（电机 B） | **10** | M2B |
| 保留 | — | 4, 5 | 不使用 |

## 供电与接地
- OLED、SHT3X、INMP441、HW-139：3.3 V。INMP441 的 **L/R 接 GND**（左声道）。
- MAX98357A：5 V（或 3.3 V，音量更小）。SD 脚悬空=开启，GAIN 悬空=9 dB。
- 电机驱动板：电机电源单独取自 5 V/电池，**与 ESP32 共地**。电机启动电流会拉低电压，可能导致 brownout 复位（串口 `reset reason: BROWNOUT`）。
- 不允许在软件中“估算”电池电量：没有电压采样电路，固件不显示电量。

## 电机方向
- 前进 = A、B 都 `+1`；左转 = A `-1`、B `+1`。如果某个轮子方向反了，用串口 `motor invert a on`（或 b），会保存到 NVS，不需要改线。
- 驱动逻辑：每个通道 INx/INy 只会有一个为 1；换向时先两脚都 0 停 40 ms（死区）；单次运行最长 1.5 s，整套动作最长 6 s；硬件定时器看门狗到时强制停止。

## 单侧电机故障（P0）
旧 DeskRobot 代码里的 `usbSafe`（USB 供电时两个电机轮流转）会让人看到“只有一边转”。新固件已删除这个逻辑，两个电机同时驱动。
是否真的修好**只能在硬件上确认**，见 `HARDWARE_TESTS.md` 第 3 项。
