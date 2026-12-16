# SwitchBot Bot BLE 协议与暖气安全机制

来源：OpenWonderLabs `SwitchBotAPI-BLE` 仓库的 `devicetypes/bot.md`（官方公开协议）。

## GATT
| 项 | UUID |
|---|---|
| Service | `cba20d00-224d-11e6-9fb8-0002a5d5c51b` |
| 写入（Write） | `cba20002-224d-11e6-9fb8-0002a5d5c51b` |
| 通知（Notify） | `cba20003-224d-11e6-9fb8-0002a5d5c51b` |

## 命令
| 命令 | 字节 |
|---|---|
| Press（按一下） | `57 01 00` |
| 带密码 Press | `57 11` + CRC32(密码) 大端 4 字节 + `00` |

## 回复（notify 第 1 字节）
`0x01` 成功 · `0x02` 错误 · `0x03` 忙 · `0x05` 不支持 · `0x06` 电量低 · `0x07` 设备已加密 · `0x08` 设备未加密 · `0x09` 密码错误。

## 广播识别
Service data UUID `0x0D00`（旧）或 `0xFD3D`（新），第 1 字节 `0x48`（'H'）= Bot；第 2 字节 bit7 = 模式；第 3 字节低 7 位 = 电量 %（这是 Bot 自己的电量，不是机器人的）。

## 固件状态机
`IDLE → REQUESTED → BLE_CONNECTED → COMMAND_SENT → BOT_ACKNOWLEDGED → PHYSICAL_STATE_UNKNOWN`，任一步失败 → `FAILED`。

- 收到 `0x01` 只说明 **Bot 已执行按压**；暖气是否真的开始加热、定时是几小时，**机器人看不到**，所以最终状态叫 `PHYSICAL_STATE_UNKNOWN`，网页和 API 一律返回 `heater_state: "unknown"`。
- **不自动重试**：重复按压可能把暖气定时切到另一个档位。失败后由人决定是否再按。

## 安全规则（全部在固件里执行，网页/后端/GPT 绕不过）
1. `heat_control` 默认 **关**：关着时任何来源的按压都被拒绝（HTTP 409）。
2. `auto_heat`（闹钟前自动预热）默认 **关**，只能在网页或串口手动打开。
3. 两次按压至少间隔 10 分钟；每天最多 3 次。
4. 没有保存有效 MAC 时拒绝。
5. 温度读数无效时自动预热不按，10 分钟后再检查。
6. 预热决定先写入 NVS 再按，重启后不会对同一次闹钟重复按。
7. 后端 GPT 工具 `request_heating` 必须 `confirmed=true`（人设要求先问“要开暖气吗？”）。

## 首次配对步骤
1. 串口 `bot scan` → 列出附近设备，`is_bot=1` 的就是 Bot。
2. `bot save C1:23:45:67:89:AB`
3. `bot connect`（只连接测试，不按）
4. `heat control on`，然后 `bot press`。
如果 Bot 在 SwitchBot App 里设了密码，把密码填进 `secrets.h` 的 `BOT_PASSWORD`。
