# 演示指南（约 3 分钟）

## 演示前 10 分钟
1. 电脑上启动后端：`cd backend` → `.venv\Scripts\python run_server.py`，看到 `voice backend ... ready`。
2. 机器人上电，串口看到 `Dashboard IP:`；手机连同一 Wi-Fi，打开该地址并登录。
3. 串口 `status`：OLED OK、audio OK、SHT3X 有读数、time synced。
4. 暖气相关：确认 Bot 已配对（`bot status`）。**演示时是否真的按暖气由你决定**：
   - 真按：`heat control on`（注意 10 分钟冷却和每天 3 次上限，彩排会消耗次数）。
   - 不按：保持 `heat control off`，演示时会显示“NOT sent: heating control is disabled”，这也是正确的安全行为。
5. 把机器人放在桌子中间，远离桌边（没有防跌落传感器）。

## 一键流程：串口输入 `demo full`
| 步骤 | 你会看到 | 讲解要点 |
|---|---|---|
| 1 | 醒来打招呼 | 状态机 + OLED 表情 |
| 2 | 模拟被摸（与真实触摸同一代码路径） | 触摸手势：点、连点、长按 |
| 3 | 读出真实房间温湿度（后端在线时用 TTS 说出来） | SHT3X 真实数据，无数据就跳过，不编造 |
| 4 | 暖气决策：温度低于目标才请求按压 | 安全规则：开关、冷却、每日上限；Bot 确认≠暖气确认 |
| 5 | 闹钟响 | 真实闹钟代码路径 |
| 6 | 模拟点按 = 贪睡（演示缩短为 20 秒） | |
| 7 | 20 秒后再次响 | |
| 8 | 模拟长按 = 停止 | |
| 9 | 屏幕显示仪表盘地址 | 手机网页实时看温度曲线、事件日志 |
| 结束 | 提示现场语音 | |

`[DEMO]` 开头的串口行逐条对应上表。任何时候输入 `x` 中止并停电机。

## 现场语音部分
长按触摸板 1 秒，说：
- "What's the temperature in here?" → 读真实温度。
- "Set an alarm for seven fifteen." → 手机网页上闹钟变成 07:15（证明 GPT 工具调用真的执行了）。
- "It's cold, can you turn on the heating?" → 机器人先问是否确认。
- "Do a little dance!" → 小幅动作。

## 备选（网络不好时）
- 串口 `demo`：只用本地功能的短演示。
- 后端掉线时机器人会说 "I can't connect right now."（需要生成离线语音，否则是提示音）。
