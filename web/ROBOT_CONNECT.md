# Connecting the web app to the robot (backend only)

The frontend is untouched. The browser talks only to the local adapter (127.0.0.1:8770); the adapter talks to the robot
over HTTP Basic (user `companion`, password = WEB_PASSWORD). The robot talks to the HeaterNode. Nothing else is needed.

Steps
1. Robot and PC on the same Wi-Fi (iPhone 2.4 GHz hotspot is the tested choice). Robot prints its Dashboard IP on serial at boot.
2. Double-click **Check.cmd**. Enter the IP and WEB_PASSWORD (hidden). It sends GET requests only and prints [ OK ] / [FAIL] / [info]
   for: login, room sensor, heater node, radiator sensor, and every condition that must hold before one heater press can be forwarded.
3. Double-click **Connect.cmd**, open http://127.0.0.1:8770/, enter the same IP and password, Connect robot.

What Check.cmd tells you
- [FAIL] cannot reach: wrong IP, different network, hotspot client isolation, robot off.
- [FAIL] login refused: WEB_PASSWORD wrong or shorter than 8 characters (robot is then read-only).
- [FAIL] Heater node: NODE_HOST/NODE_TOKEN not in the robot secrets.h, or node not on the same network.
- Heating "BLOCKED now" lists exactly which rule blocks it (control switch off, cooldown, 3/day, node data older than 20 s...). This is normal and safe.

Safety (unchanged)
- No command is sent by Check.cmd. Heating needs: Allow supervised at connect, robot heat control ON, auto preheat OFF, a confirmation click, one press, no retry.
- HTTP 202 is "requested", not "warm". Only the node verdict `confirmed` (>= 2 C rise) counts.
- Password is only held in memory for the session; never written to disk or logs.

Files added: server/diagnose.py, server/test_diagnose.py, check_robot.py, Check.cmd, ROBOT_CONNECT.md. No existing file changed.
