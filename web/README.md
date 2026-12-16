# AubreeBOT

**V6 robot gateway edition** — Start Connect.cmd and see [LINKED.md](LINKED.md) for robot + HeaterNode pairing on port 8770. The older launch modes below are separate.

Double-click Demo.cmd on this PC or run `python demo.py` with Python 3.9+. Open http://127.0.0.1:8765/?demo and keep the console open. The included build needs no npm install, internet, keys or device. Stop with Ctrl+C. Use only one server on this port.

For development use Node 24, npm ci, npm test and npm run build. Run npm run test:e2e against the local demonstration. Browser tests require Playwright Chromium. Screenshots go to ../../outputs/aubreebot relative to web. Install requirements.txt in a dedicated Python environment and run python -m pytest server -q for transport tests.

For robot mode run python -m uvicorn server.app:app_factory --factory --host 127.0.0.1 --port 8765 and open /. Set ROBOT_URL and ROBOT_WEB_PASSWORD in the server environment only. Leave ALLOW_SUPERVISED_HEATING unset for monitoring. A value of 1 permits supervised requests only when device checks also pass. No unattended scheduling. Never publish the local data folder. Remove the new web directory to roll back after stopping its server.


## Studio edition
The existing Demo.cmd starts a static-only preview. Use /?demo for simulated readings. Live requires the separate adapter above. Use a fresh local database when testing. Device credentials belong only in process environment variables.

For Ask Aubree, configure a dedicated voice service with ENABLE_TOOLS=false, set VOICE_BACKEND_URL and VOICE_DEVICE_TOKEN on the adapter, then set AUBREE_CHAT_WITHOUT_TOOLS=1 only after checking that deployment. This flag is operator attestation. The existing backend does not expose a verifiable tools-disabled flag. Leave it unset for demo or a tool-enabled deployment. Speak remains separate. A browser local voice may be unavailable.

The installed app uses its own web directory. Back up data before migration. The previous app is in work/web-before-redesign in the delivery workspace. Restore only the previous web files with the app stopped, preserving any data directory. Firmware and the original voice service need no rollback.
