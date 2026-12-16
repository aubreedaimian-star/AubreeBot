"""Exercise the real adapter against an isolated ESP32 transport."""
import json
import httpx
from fastapi.testclient import TestClient
from .app import create_app


def test_morning_commands(tmp_path):
    writes = []
    def robot(request):
        if request.method == 'POST':
            assert request.headers['X-Aubree'] == 'app'
            writes.append((request.url.path, json.loads(request.content)))
            return httpx.Response(200, json={'success': True, 'ticket': 35})
        return httpx.Response(200, json={'alarm': {'catch_me': False},
                                         'heating': {'auto_preheat': False}})

    app = create_app(tmp_path/'commands.db', 'http://fake', True, httpx.MockTransport(robot))
    with TestClient(app) as client:
        def post(path, expected=200, **body):
            result = client.post('/api/v1/'+path, json=body,
                                 headers={'Origin':'http://testserver','X-Companion-Action':'1'})
            assert result.status_code == expected, result.text
            return result.json()
        ticket = post('robot/drive', action='prepare', direction='forward')['ticket']
        post('robot/drive', action='pulse', ticket=ticket, seq=1, direction='left')
        post('robot/drive', action='release', ticket=ticket)
        assert [data['action'] for _, data in writes] == ['prepare', 'pulse', 'release']
        post('robot/drive', 422, action='pulse', ticket=0, seq=1)
        post('robot/stop')
        post('robot/floor', action='verify_floor', enabled=True)
        post('node/mode', mode='local')
        post('settings/device', temperature_offset=-1.2)
        post('settings/device', 422, temperature_offset=-5.1)
        assert [path for path, _ in writes[-4:]] == ['/api/stop','/api/floor','/api/node/mode','/api/settings']
        post('alarm', hour=7, minute=30, settings=dict(catch_me=True, auto_heat=True,
              snooze_minutes=5, volume=35, target_temperature=20, preheat_minutes=30))
        assert writes[-3][1]['auto_heat'] is False and writes[-3][1]['catch_me']
        assert writes[-2:] == [('/api/alarm', {'hour':7,'minute':30}),
                              ('/api/settings', {'auto_heat':True})]
