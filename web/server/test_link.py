import time,uuid,httpx,pytest,json
from fastapi.testclient import TestClient
from .app import create_app

@pytest.mark.parametrize('case',['ok','blocked','auth','offline','stale','invalid','watching','confirmed','disabled','wrong_ack','timeout','no_data','no_rise','denied','controls'])
def test_gateway(case,tmp_path,monkeypatch):
    posts=[]
    pair=dict(robot='192.168.1.11',password='dummyPassword',supervised=case!='blocked')
    verdict=case if case in ('watching','confirmed','no_rise','no_data') else 'none'
    def device(req):
        assert req.url.host==pair['robot']
        assert req.headers['authorization'].startswith('Basic ') and 'x-device-token' not in req.headers
        if case=='auth':return httpx.Response(401)
        if req.method=='POST':
            posts.append((req.url.path,json.loads(req.content)))
            if case=='timeout':raise httpx.ReadTimeout('timeout')
            if case=='denied':return httpx.Response(409)
            return httpx.Response(200 if case=='wrong_ack' or case=='controls' else 202,json={'success':True})
        if req.url.path!='/api/status':return httpx.Response(200,json={})
        return httpx.Response(200,json=dict(environment={},node=dict(last_press_http=0,configured=True,reachable=case!='offline',press_allowed=True,radiator_valid=True,age_s=30 if case=='stale' else 2,verdict=verdict,radiator_c=None if case=='invalid' else 23,max_rise_c=3),heating=dict(control_enabled=case!='disabled',auto_preheat=False,press_allowed_now=True,presses_today=0,cooldown_s=0)))
    with TestClient(create_app(tmp_path/'test.db',transport=httpx.MockTransport(device),pairing=True)) as c:
        def post(path,body):
            return c.post('/api/v1/'+path,headers={'Origin':'http://testserver','X-Companion-Action':'1'},json=body)
        def status():
            res=c.get('/api/v1/robot/status')
            assert 'dummy' not in res.text
            return res.json()
        assert not status()['paired']
        assert post('connect',dict(pair,robot='127.0.0.1')).status_code==422
        assert post('connect',dict(pair,node='192.168.1.12')).status_code==422
        res=post('connect',pair)
        if case=='auth':
            assert res.status_code==409 and not status()['paired']
            return
        assert res.status_code==200 and status()['online']
        if case=='controls':
            for path,body,expected in [('robot/stop',{},'/api/stop'),('robot/expression',{'expression':'gentle'},'/api/expression'),('robot/motor',{'direction':'left','duration_ms':300},'/api/motor'),('settings/device',{'volume':55},'/api/settings'),('heating/switch',{'enabled':True,'confirm':True},'/api/settings')]:
                assert post(path,body).status_code==200
                assert posts[-1]==(expected,{'heat_control':True} if path=='heating/switch' else body)
            assert post('robot/motor',dict(direction='forward',duration_ms=300)).status_code==409
            assert post('robot/stop',{}).status_code==200
            assert post('robot/motor',dict(direction='forward',duration_ms=1501)).status_code==422
            for face in ['charging','low_battery']:assert post('robot/expression',dict(expression=face)).status_code==422
            assert post('settings/device',dict(volume=56)).status_code==422
            assert len(posts)==6
            return
        body={'id':str(uuid.uuid4()),'confirm':True}
        expected=200 if case in ('ok','confirmed','no_rise') else 502 if case in ('wrong_ack','timeout') else 409
        assert post('heating/request',body).status_code==expected
        if expected==200:assert status()['status']['node']['verdict']=='queued'
        if expected==502:assert status()['outcome_unknown']
        assert post('heating/request',body).status_code==409
        assert posts==([('/api/bot/press',{'source':'app'})] if expected!=409 or case=='denied' else [])
        if case=='ok':
            verdict='watching'
        assert post('disconnect',{}).status_code==200
        assert not status()['paired'] and not status()['online']
        assert post('heating/request',body).status_code==409
