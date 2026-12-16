# 机器人 Web API（端口 80）

- 地址：`http://<机器人IP>/`（开机串口打印 `Dashboard IP: x.x.x.x`）。手机网页仪表盘也在 `/`。
- 认证：HTTP Basic，用户名 `companion`，密码 = `secrets.h` 的 `WEB_PASSWORD`（**至少 8 位**）。
- 没设密码或少于 8 位：**只读模式**，所有 GET 可看，所有 POST 返回 403。
- **只用 HTTP，仅限可信局域网**。不要做端口转发到公网。
- POST 请求体为 JSON（`Content-Type: application/json`），也接受同名表单参数。
- 通用回复：`{"success": true|false, "message": "..."}`；参数错误 400，安全规则拒绝 409，认证失败 401。

## 读取（GET）
| 路径 | 内容 |
|---|---|
| `/api/status` | 状态、表情、运行时间、内存、复位原因、时间、Wi-Fi、语音、电机、音频、environment、alarm、heating、bot |
| `/api/environment` | `valid, temperature, humidity, age_s, sensor_present, error`（无效时温度为 null，绝不编造） |
| `/api/history` | 最近 120 个每分钟温湿度点 |
| `/api/events` | 最近 32 条事件日志 |
| `/api/alarm` | `enabled, hour, minute, ringing, snoozed, snooze_minutes, next, time_valid, preheat_note` |
| `/api/bot/status` | `mac, ble_ready, busy, activity, press_state, acknowledged, response_code, response, detail, heater_state:"unknown", scan[]` |

## 控制（POST，需要密码）
| 路径 | 请求体 | 说明 |
|---|---|---|
| `/api/alarm` | `{"hour":7,"minute":30}` | 设置并开启每日闹钟（英国时间） |
| `/api/alarm/cancel` | `{}` | 关闭闹钟 |
| `/api/alarm/snooze` | `{"minutes":5}` | 正在响时贪睡 |
| `/api/alarm/stop` | `{}` | 停止响铃 |
| `/api/alarm/test` | `{}` | 立即响一次测试 |
| `/api/motor` | `{"direction":"forward","duration_ms":600}` | forward/backward/left/right/wiggle/dance/stop；≤1500 ms |
| `/api/stop` | `{}` | 紧急停止电机 |
| `/api/expression` | `{"expression":"happy"}` | happy, excited, sleepy, surprised, shy, cold, thinking, info |
| `/api/bot/press` | `{"source":"web"}` | 202=已排队（结果看 `/api/bot/status`），409=安全规则拒绝 |
| `/api/bot/scan` | `{}` | 扫描 5 秒 |
| `/api/bot/mac` | `{"mac":"C1:23:45:67:89:AB"}` | 保存 Bot MAC |
| `/api/settings` | 任意组合：`volume`(0-85), `target_temperature`(10-26), `preheat_minutes`(5-180), `snooze_minutes`(1-30), `auto_heat`, `heat_control`, `invert_a`, `invert_b` | 只保存改变的项 |
| `/api/sleep` `/api/wake` | `{}` | 睡眠 / 唤醒 |
| `/api/say` | `{"text":"Hello"}` | 让后端 TTS 读一句（需要后端在线） |

## 示例（PowerShell）
```powershell
$c = Get-Credential companion        # 输入 WEB_PASSWORD
Invoke-RestMethod http://192.168.1.50/api/status -Credential $c -AllowUnencryptedAuthentication
Invoke-RestMethod http://192.168.1.50/api/alarm -Method Post -Credential $c -AllowUnencryptedAuthentication `
  -ContentType application/json -Body '{"hour":7,"minute":15}'
```

## 后端 → 机器人
后端 `app/robot_bridge.py` 用同一套 API 执行 GPT 工具调用（需要后端 `.env` 设 `ROBOT_WEB_PASSWORD` = 同一个密码）。
GPT 工具：`get_environment, set_alarm, cancel_alarm, snooze_alarm, request_heating, set_target_temperature, set_preheat_time, set_expression, move_robot, sleep_robot, get_robot_status`。
只有机器人返回 `success:true` 才算执行成功；暖气只有 Bot 回 `0x01` 才算“按下了”，并且明确告诉 GPT 暖气实际状态未知。

## 新增（宠物页与环境感知）
| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/pet` | 手机宠物页（可添加到主屏幕） |
| GET | `/manifest.json` `/icon.png` | 主屏幕图标与名称（公开静态文件，不含数据） |
| GET | `/api/insight` | 舒适度、湿度等级、趋势、暖气推断、好感度 |
| GET | `/api/day` | 最近 24 小时，每 10 分钟一个点 `{t, h}`（内存中，重启清空） |
| GET | `/api/wakelog` | 最近 7 个早晨：`ring_epoch`、`minutes_to_up`（null = 未确认起床）、`snoozes`、`preheated`、`temp_ring`、`temp_up` |
| POST | `/api/pet` | 摸摸它：好感度 +4，空闲时开心脸 + 台词，不动电机（需要写权限） |
`/api/status` 里也新增了 `insight` 字段。
