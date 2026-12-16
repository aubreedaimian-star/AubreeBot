import uuid,httpx,pytest
from fastapi.testclient import TestClient
from .app import create_app

@pytest.mark.parametrize('case',['previous_denial','previous_timeout','offline','busy','denied','invalid','stale','cooldown','limit','auto','timeout','accepted'])
def test_guard(case,tmp_path):
    sent=[]
    def robot(req):
        if req.method=='POST':
            sent.append(req.url.path)
            if case=='timeout':raise httpx.ReadTimeout('timeout')
            return httpx.Response(202,json={'success':True})
        return httpx.Response(200,json={'node':dict(last_press_http={'previous_denial':409,'previous_timeout':-1}.get(case,0),configured=True,reachable=case!='offline',press_allowed=case!='busy',radiator_valid=case!='invalid',age_s=21 if case=='stale' else 1,verdict='none',radiator_c=20),'heating':dict(control_enabled=True,auto_preheat=case=='auto',press_allowed_now=case!='denied',presses_today=3 if case=='limit' else 0,cooldown_s=100 if case=='cooldown' else 0)})
    with TestClient(create_app(tmp_path/'test.db','http://fake',True,httpx.MockTransport(robot))) as client:
        def post():
            return client.post('/api/v1/heating/request',headers={'Origin':'http://testserver','X-Companion-Action':'1'},json={'id':str(uuid.uuid4()),'confirm':True})
        assert post().status_code=={'timeout':502,'accepted':200}.get(case,409)
        assert post().status_code==409
        assert sent==(['/api/bot/press'] if case in ('timeout','accepted') else [])

