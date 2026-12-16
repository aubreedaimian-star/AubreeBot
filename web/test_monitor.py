from live_monitor import monitor,target
import httpx,pytest
from fastapi.testclient import TestClient

def test_readonly(tmp_path):
    calls=[]
    def fake(req):
        calls.append(req.method)
        return httpx.Response(200,json={'environment':{'temperature':19,'humidity':42,'valid':True,'age_s':1}} if req.url.path=='/api/status' else {})
    with TestClient(monitor(target('192.168.1.23'),tmp_path/'db',httpx.MockTransport(fake)),base_url='http://127.0.0.1:8767') as client:
        status=client.get('/api/v1/robot/status').json()
        assert status['online'] and status['status']['environment']['temperature']==19
        for path in ['robot/pet','heating/request','alarm','voice/say']:
            assert client.post('/api/v1/'+path,headers={'origin':'http://127.0.0.1:8767','x-companion-action':'1'},json={}).status_code==403
        assert set(calls)=={'GET'}
        with pytest.raises(ValueError):target('8.8.8.8')

