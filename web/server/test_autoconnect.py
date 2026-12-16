import httpx, sys, pathlib
from fastapi.testclient import TestClient
from .app import create_app
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
import autoconnect

def robot(req):
    if req.headers.get('authorization') is None: return httpx.Response(401)
    return httpx.Response(200, json=dict(environment={}, node={}, heating={}) if req.url.path == '/api/status' else {})

def test_pair_ok_and_bad(tmp_path):
    with TestClient(create_app(tmp_path / 't.db', transport=httpx.MockTransport(robot), pairing=True)) as c:
        assert autoconnect.pair(c, '', '127.0.0.1', 'dummyPassword')[0] is False      # not a LAN address
        ok, msg = autoconnect.pair(c, '', '192.168.1.11', 'short')
        assert ok is False and 'dummy' not in msg
        assert autoconnect.pair(c, '', '172.20.10.3', 'dummyPassword') == (True, 'Connected.')
        assert c.get('/api/v1/robot/status').json()['paired'] is True
