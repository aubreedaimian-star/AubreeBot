from .diagnose import diagnose
from . import link
import pytest

def good():
    return dict(firmware='x', state='IDLE', expression='idle', uptime_s=100,
        environment=dict(valid=True, temperature=22.1, humidity=45, age_s=3),
        node=dict(configured=True, reachable=True, press_allowed=True, radiator_valid=True, radiator_c=20.0, age_s=2, verdict='none', last_press_http=0, detail='ok'),
        heating=dict(control_enabled=True, auto_preheat=False, cooldown_s=0, presses_today=0, press_allowed_now=True),
        proximity=dict(available=False))

def by(rows, area): return [r for r in rows if r[1] == area]

def test_all_good_reaches_the_press_condition():
    rows = diagnose(good())
    assert by(rows, 'Heating')[0][0] is True
    assert not any(ok is False for ok, a, m in rows)

@pytest.mark.parametrize('mutate,text', [
    (lambda s: s['heating'].update(control_enabled=False), 'switch is ON'),
    (lambda s: s['heating'].update(auto_preheat=True), 'preheat is OFF'),
    (lambda s: s['heating'].update(cooldown_s=300), 'cooldown'),
    (lambda s: s['heating'].update(presses_today=3), 'fewer than 3'),
    (lambda s: s['node'].update(press_allowed=False), 'lockout'),
    (lambda s: s['node'].update(age_s=30), '20 s'),
    (lambda s: s['node'].update(verdict='watching'), 'observation'),
    (lambda s: s['node'].update(last_press_http=409), 'previous press'),
    (lambda s: s['node'].update(radiator_valid=False), 'radiator'),
    (lambda s: s['node'].update(reachable=False), 'reachable'),
])
def test_each_blocker_is_named(mutate, text):
    s = good(); mutate(s)
    heating = by(diagnose(s), 'Heating')[0]
    assert heating[0] is None and text in heating[2]

def test_node_not_configured_and_foreign_device():
    s = good(); s['node']['configured'] = False
    assert by(diagnose(s), 'Heater node')[0][0] is False
    rows = diagnose({'hello': 1})
    assert rows[0][0] is False and len(rows) == 1

def test_stale_room_sensor_is_a_failure_not_a_number():
    s = good(); s['environment']['age_s'] = 500
    assert by(diagnose(s), 'Room sensor')[0][0] is False

def test_matches_the_adapter_guard():
    # the adapter forwards a press exactly when diagnose() says every condition is met
    import httpx, json, uuid
    from fastapi.testclient import TestClient
    from .app import create_app
    import tempfile, pathlib
    for mutate, expect in [(lambda s: None, 200), (lambda s: s['heating'].update(control_enabled=False), 409), (lambda s: s['node'].update(age_s=30), 409)]:
        s = good(); mutate(s)
        def device(req):
            if req.method == 'POST': return httpx.Response(202, json={'success': True})
            return httpx.Response(200, json=s if req.url.path == '/api/status' else {})
        d = pathlib.Path(tempfile.mkdtemp())
        with TestClient(create_app(d / 't.db', transport=httpx.MockTransport(device), pairing=True)) as c:
            h = {'Origin': 'http://testserver', 'X-Companion-Action': '1'}
            assert c.post('/api/v1/connect', headers=h, json=dict(robot='192.168.1.11', password='dummyPassword', supervised=True)).status_code == 200
            r = c.post('/api/v1/heating/request', headers=h, json=dict(id=str(uuid.uuid4()), confirm=True))
            would = by(diagnose(s), 'Heating')[0][0] is True
            assert (r.status_code == 200) == would == (expect == 200)
