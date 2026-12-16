# Aubree V6 · 机器人网关版

双击 Connect.cmd，浏览器访问 http://127.0.0.1:8770/ 。Windows 初次安装需 Python 3.9+、py 启动器和网络。已安装版有独立 .venv。前端预先构建，服务只监听本机。

1. 电脑、机器人和 HeaterNode 连接同一个可信、允许互访的 Wi-Fi。使用机器人串口显示的 Dashboard IP 和 WEB_PASSWORD。用户名固定 companion。HTTP 未加密，请先核实地址。密码只在会话内使用。Settings → Disconnect robot 断开，关闭标签页不会停止服务。历史记录保存在本机。
2. Windows 下可以展开 USB diagnostics，确认填入机器人串口并关闭占用它的串口监视器，点击 Read robot via USB。读取一次 status，识别 V6 后读取 node。显示采样时间、房间读数、表情和节点状态，并在有 IP 时自动填入。这是单次串口诊断，无法替代网络控制。
3. 点击 Connect robot。浏览器仅访问本机中转服务，中转服务只用 Basic 登录机器人。HeaterNode 由机器人管理，应用不读取节点令牌、不查询节点端点。Environment 显示机器人报告的节点状态、暖气片温度、峰值和验证结果。节点不可达或状态超过 20 秒时显示未知。cannot resolve NODE_HOST 表示机器人无法解析固件配置的节点地址。电脑填写机器人 IP 不会改变机器人内部的节点地址。
4. Settings 可发送 OLED 表情、设置 0–55 音量、测试闹钟、单步移动 300 毫秒和 STOP。操作前清空移动路径，留在设备旁。STOP 会中断电机、语音和正在响的闹钟，依赖网络，不能保证在断网时到达。仅在现场监督下使用。语音依赖原后端，参见 README。
5. 默认不授权网页请求供暖。现场核查后可在连接时选择 Allow supervised。Environment 中的机器人总开关持久化保存，单独确认，开启不会发送按压。自动预热开启时应用禁止手动请求。确认 Request +30 min 后应用读取机器人最新状态，仅允许通过机器人发一次请求。固件冷却 10 分钟、每日上限 3 次，应用再保留 20 分钟观察期。没有自动重试。停止或断开应用不能取消已启动的计时器。
6. 机器人排队和节点 HTTP 202 都不证明暖气变热。watching 表示观察中，confirmed 且峰值至少 2 °C 才显示升温确认，no_rise 表示未达到升温阈值，no_data 表示无法验证。其他热源也能导致温升。固件不回传基线、经过时长或电流，实机页不补造这些值。

Demo.cmd 提供独立模拟。Live.cmd 是原有只读监控。测试指令为 npm ci、npm test、npm run build、npx playwright test -c preview.config.ts、python -m pytest server test_monitor.py -q。浏览器测试需 Playwright Chromium。压缩包不含密钥、数据库、固件或 Python 环境。
