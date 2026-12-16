"""Read-only connection check for the AubreeBOT web adapter. Sends only GET requests. Typed password is never printed or saved."""
import getpass
import sys
import httpx
from server import link
from server.diagnose import diagnose

def main():
    ip = input('Robot Dashboard IP (printed by the robot at boot, e.g. 172.20.10.3): ').strip()
    try:
        origin = link.origin(ip)
    except Exception:
        print('Not a local IPv4 address (192.168.x.x, 10.x.x.x or 172.16-31.x.x).'); return 1
    password = getpass.getpass('Robot WEB_PASSWORD (hidden): ')
    auth = httpx.BasicAuth('companion', password)
    with httpx.Client(timeout=4, trust_env=False) as c:
        for path in ('/api/status',):
            try:
                r = c.get(origin + path, auth=auth)
            except httpx.HTTPError as err:
                print('[FAIL] cannot reach %s (%s). Same Wi-Fi? Firewall? Is the robot on?' % (origin, type(err).__name__)); return 1
            if r.status_code in (401, 403):
                print('[FAIL] the robot refused the login: check WEB_PASSWORD (min 8 characters) and that the user name is companion'); return 1
            if r.status_code != 200:
                print('[FAIL] HTTP', r.status_code); return 1
            try:
                data = r.json()
            except ValueError:
                print('[FAIL] the answer is not JSON: this is not the robot'); return 1
        print('[ OK ] reached the robot at', origin, 'and the login works')
        bad = 0
        for ok, area, msg in diagnose(data):
            tag = '[ OK ]' if ok is True else '[FAIL]' if ok is False else '[info]'
            bad += ok is False
            print('%s %-16s %s' % (tag, area, msg))
        # write permission is only reported, never exercised
        print('[info] Control needs WEB_PASSWORD of 8+ characters on the robot; this check never sends a command.')
        return 1 if bad else 0

if __name__ == '__main__':
    sys.exit(main())
