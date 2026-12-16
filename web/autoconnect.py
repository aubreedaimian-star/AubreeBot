"""One-step connect: starts the local gateway (same as connect.py), pairs it with the robot, opens the page.
Password is typed here (hidden), kept only in memory, never printed or saved. Nothing is sent to the robot except GET /api/status."""
import getpass
import json
import os
import sys
import threading
import time
import urllib.request
import webbrowser
from pathlib import Path

URL = 'http://127.0.0.1:8770'
DEFAULT_IP = os.environ.get('ROBOT_IP', '172.20.10.3')

def pair(client, base, ip, password, supervised=False):
    """POST /api/v1/connect. Returns (ok, message). `client` is httpx-like."""
    res = client.post(base + '/api/v1/connect', headers={'Origin': URL if base else 'http://testserver', 'X-Companion-Action': '1'},
                      json={'robot': ip, 'password': password, 'supervised': supervised})
    if res.status_code == 200:
        return True, 'Connected.'
    try:
        detail = res.json().get('detail', '')
    except ValueError:
        detail = ''
    if isinstance(detail, list):
        detail = 'check the IP and password (8+ characters)'
    return False, str(detail) or 'HTTP %d' % res.status_code

def gateway_running():
    try:
        with urllib.request.build_opener(urllib.request.ProxyHandler({})).open(URL + '/api/v1/robot/status', timeout=1) as r:
            return json.load(r)
    except (OSError, ValueError):
        return None

def main():
    os.chdir(Path(__file__).resolve().parent)
    ip = input('Robot IP [%s]: ' % DEFAULT_IP).strip() or DEFAULT_IP
    password = getpass.getpass('Robot WEB_PASSWORD (hidden): ')
    import httpx
    import uvicorn
    from server.app import create_app
    os.environ['APP_ORIGINS'] = URL
    os.environ.pop('ROBOT_URL', None)
    state = gateway_running()
    if state and state.get('gateway'):
        if state.get('paired'):
            print('Already connected. Opening the page.')
            webbrowser.open(URL); return 0
        print('Gateway already running; pairing it.')
    else:
        app = create_app('data/paired.sqlite', pairing=True)
        server = uvicorn.Server(uvicorn.Config(app, host='127.0.0.1', port=8770, access_log=False))
        threading.Thread(target=server.run, daemon=True).start()
        for _ in range(50):
            if gateway_running(): break
            time.sleep(0.2)
        else:
            print('The local service did not start. Is port 8770 used by another program?'); return 1
    with httpx.Client(timeout=8, trust_env=False) as c:
        ok, msg = pair(c, URL, ip, password)
    password = None
    if not ok:
        print('[FAIL]', msg)
        print('Check: same hotspot, correct IP, password at least 8 characters, user name is fixed.')
        return 1
    print('[ OK ] Connected to', ip, '- page: ' + URL)
    print('Keep this window open. Ctrl+C stops the service and forgets the connection.')
    webbrowser.open(URL)
    if 'server' in locals():
        try:
            while True: time.sleep(1)
        except KeyboardInterrupt:
            server.should_exit = True
    return 0

if __name__ == '__main__':
    sys.exit(main())
