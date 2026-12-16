"""Independent local adapter. Never imports or modifies the legacy voice backend."""
from __future__ import annotations
import asyncio
from . import link, usb
from fastapi.exceptions import RequestValidationError
import contextlib
import json
import os
import sqlite3
import time
import uuid
from contextlib import asynccontextmanager
from datetime import datetime, timezone, timedelta
from pathlib import Path
from typing import Optional, Literal
from urllib.parse import urlparse
from zoneinfo import ZoneInfo
import httpx
from fastapi import FastAPI, HTTPException, Request, WebSocket, WebSocketDisconnect
from fastapi.responses import JSONResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, Field, ConfigDict, AwareDatetime

def now(): return datetime.now(timezone.utc).isoformat()
def day(): return datetime.now(ZoneInfo('Europe/London')).date().isoformat()

class Strict(BaseModel):
    model_config = ConfigDict(extra='forbid')
class Event(Strict):
    id: uuid.UUID
    at: Optional[AwareDatetime] = None
    kind: Literal['pet','chat','memory'] = 'pet'
    text: str = Field(default='',max_length=500)
class Drive(Strict):
    action:Literal['prepare','pulse','release','mode']
    direction:Optional[Literal['forward','backward','left','right','explore']]=None
    ground:bool=Field(default=False,strict=True)
    ticket:Optional[int]=Field(default=None,ge=1,le=4294967295)
    seq:Optional[int]=Field(default=None,ge=1,le=10000)
    mode:Optional[Literal['manual','stay','explore']]=None

class Floor(Strict):
    action:Literal['calibrate','floor_mode','verify_floor']
    enabled:bool=Field(strict=True)

class NodeMode(Strict):
    mode:Literal['manual','robot','local']

class Heat(Strict):
    reheat:bool=Field(default=False,strict=True)
    id: uuid.UUID
    confirm: bool=Field(strict=True)
class Schedule(Strict):
    hour: int = Field(ge=0,le=23)
    minute: int = Field(ge=0,le=59)
class Snooze(Strict):
    minutes: int = Field(default=5,ge=1,le=30)
class DeviceSettings(Strict):
    temperature_offset:Optional[float]=Field(default=None,ge=-5,le=5)
    catch_me:Optional[bool]=Field(default=None,strict=True)
    auto_heat:Optional[bool]=Field(default=None,strict=True)
    volume: Optional[int] = Field(default=None,strict=True,ge=0,le=55)
    snooze_minutes: Optional[int] = Field(default=None,ge=1,le=30)
    target_temperature: Optional[float] = Field(default=None,ge=10,le=26)
    preheat_minutes: Optional[int] = Field(default=None,ge=5,le=180)
class Alarm(Schedule):
    settings:Optional[DeviceSettings]=None

class Telemetry(Strict):
    id: uuid.UUID
    temperature: float = Field(ge=-40,le=85)
    humidity: float = Field(ge=0,le=100)
class Chat(Strict):
    text: str = Field(min_length=1,max_length=500)
class Placement(Strict):
    id: Literal['bed-oak','bed-moss','desk','bookshelf','plant-fern','plant-flower','plant-vine','lamp-amber','lamp-sage','rug-rust','rug-blue','diary','thermometer']
    x: int = Field(strict=True,ge=2,le=17)
    y: int = Field(strict=True,ge=3,le=13)
class Room(Strict):
    layout: list[Placement] = Field(max_length=20)
    wallpaper: Literal['botanical','sage']='botanical'
    floor: Literal['oak','sage']='oak'
class Prefs(Strict):
    low: float = Field(ge=10,le=26)
    high: float = Field(ge=10,le=26)
    humidityHigh: int = Field(ge=30,le=95)
    scarf: bool=False

class Move(Strict):
    direction:Literal['forward','backward','left','right']
    duration_ms:int=Field(strict=True,ge=100,le=600)
class Mood(Strict):
    expression:Literal['happy','excited','sleepy','sleeping','surprised','shy','cold','thinking','heating','target_ok','wifi_ok','curious','content','angry','sad','waking','gentle','mischievous','annoyed','bashful']
class Switch(Strict):
    enabled:bool=Field(strict=True)
    confirm:Literal[True]

def create_app(db_path=None, robot_url=None, allow_heating=None, transport=None, pairing=False):
    path=Path(db_path or os.getenv('COMPANION_DB','data/companion.sqlite'))
    path.parent.mkdir(parents=True,exist_ok=True)
    robot_url=(robot_url or os.getenv('ROBOT_URL','')).rstrip('/')
    if robot_url:
        parsed=urlparse(robot_url)
        if parsed.scheme not in ('http','https') or not parsed.hostname or parsed.username or parsed.password or parsed.query or parsed.path not in ('','/'):
            raise ValueError('ROBOT_URL must be a plain HTTP(S) origin without credentials or path')
    allow_heating=allow_heating if allow_heating is not None else os.getenv('ALLOW_SUPERVISED_HEATING')=='1'
    auth=httpx.BasicAuth('companion',os.getenv('ROBOT_WEB_PASSWORD',''))
    voice_url=os.getenv('VOICE_BACKEND_URL','http://127.0.0.1:8000').rstrip('/')
    origins=set(os.getenv('APP_ORIGINS','http://127.0.0.1:8765,http://localhost:8765,http://127.0.0.1:5173,http://localhost:5173,http://testserver').split(','))
    allowed_hosts={urlparse(o).netloc for o in origins}
    db=sqlite3.connect(str(path),check_same_thread=False)
    db.row_factory=sqlite3.Row
    db.executescript('''
    PRAGMA journal_mode=WAL;
    CREATE TABLE IF NOT EXISTS devices(id TEXT PRIMARY KEY, at TEXT NOT NULL, payload TEXT NOT NULL);
    CREATE TABLE IF NOT EXISTS environment_samples(id TEXT PRIMARY KEY, at TEXT NOT NULL, temperature REAL, humidity REAL, source TEXT NOT NULL);
    CREATE INDEX IF NOT EXISTS sample_time ON environment_samples(at);
    CREATE TABLE IF NOT EXISTS robot_events(id TEXT PRIMARY KEY, at TEXT NOT NULL, kind TEXT NOT NULL, payload TEXT NOT NULL);
    CREATE TABLE IF NOT EXISTS alarm_sessions(id TEXT PRIMARY KEY, at TEXT NOT NULL, payload TEXT NOT NULL);
    CREATE TABLE IF NOT EXISTS companion_profiles(id TEXT PRIMARY KEY, at TEXT NOT NULL, payload TEXT NOT NULL);
    CREATE TABLE IF NOT EXISTS friendship_events(id TEXT PRIMARY KEY, at TEXT NOT NULL, reward_day TEXT NOT NULL, xp INTEGER NOT NULL);
    CREATE TABLE IF NOT EXISTS inventory_items(id TEXT PRIMARY KEY, at TEXT NOT NULL, payload TEXT NOT NULL);
    CREATE TABLE IF NOT EXISTS room_layouts(id TEXT PRIMARY KEY, at TEXT NOT NULL, payload TEXT NOT NULL);
    CREATE TABLE IF NOT EXISTS user_settings(id TEXT PRIMARY KEY, at TEXT NOT NULL, payload TEXT NOT NULL);
    ''')
    db.execute('INSERT OR IGNORE INTO companion_profiles VALUES(?,?,?)',('local',now(),json.dumps({'adopted':day()})))
    db.commit()
    snapshot={'online':False,'updated_at':None,'status':{},'day':[],'mornings':[],'events':[],'error':'Robot not configured','sequence':0}
    cached=db.execute("SELECT payload FROM devices WHERE id='robot'").fetchone()
    if cached:
        snapshot.update(json.loads(cached['payload']))
        snapshot.update(online=False,error='Waiting for a fresh reading')
    press_lock=pairing_lock=None


    if pairing:
        robot_url=''
        allow_heating=False
        snapshot.update(online=False,status={},events=[],day=[],mornings=[],updated_at=None,error='Connect the robot')
    next_move=0
    meta_row=db.execute("SELECT payload FROM devices WHERE id='event-clock'").fetchone()
    event_clock=json.loads(meta_row[0]) if meta_row else {'boot':str(uuid.uuid4()),'uptime':0}
    def put(table,id,payload):
        # table names only come from internal constants, never request input.
        db.execute(f'INSERT OR REPLACE INTO {table}(id,at,payload) VALUES(?,?,?)',(id,now(),json.dumps(payload)))
        db.commit()
    def profile():
        p=json.loads(db.execute("SELECT payload FROM companion_profiles WHERE id='local'").fetchone()[0])
        row=db.execute('SELECT COALESCE(SUM(xp),0) xp,COUNT(*) interactions FROM friendship_events').fetchone()
        return {**p,**dict(row)}
    async def read_robot(client,endpoint):
        if not robot_url: raise HTTPException(409,'Configure the robot on the server first.')
        response=await client.get(robot_url+endpoint,auth=auth)
        response.raise_for_status()
        return response.json()
    async def refresh(client):
        if not robot_url: return
        try:
            status=await read_robot(client,'/api/status')
            stamp=now()
            if pairing:link.validate(status)
            # Associate a new check with a request only after seeing a fresh transition.
            n=status.get('node') or {}
            last=db.execute("SELECT id,at,payload FROM robot_events WHERE kind='heating_request' ORDER BY at DESC LIMIT 1").fetchone()
            if last and stamp>last[1] and n.get('reachable') is True and n.get('configured') is True:
                record=json.loads(last[2])
                age=(datetime.fromisoformat(stamp)-datetime.fromisoformat(last[1])).total_seconds()
                if (0<=age<1200 and type(n.get('age_s')) in (float,int) and 0<=n['age_s']<=min(20,age)
                    and n.get('last_press_http')==202 and n.get('verdict') in ('watching','confirmed','no_rise','no_data')
                    and n.get('verdict')!=record.get('previous') and not record.get('observed')):
                    record['observed']=True
                    with db:db.execute('UPDATE robot_events SET payload=? WHERE id=?',(json.dumps(record),last[0]))
            if pairing and snapshot['sequence']%15!=14:
                snapshot.update(online=True,updated_at=stamp,status=status,error='',sequence=snapshot['sequence']+1)
                put('devices','robot',snapshot)
                env=status.get('environment',{})
                if env.get('valid') and type(env.get('age_s')) in (int,float) and 0<=env['age_s']<=120:
                    sid='robot:'+datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M')
                    with db:db.execute('INSERT OR IGNORE INTO environment_samples VALUES(?,?,?,?,?)',(sid,stamp,env.get('temperature'),env.get('humidity'),'robot'))
                return
            async def optional(path):
                try:
                    value=await read_robot(client,path)
                    return value if isinstance(value,dict) else {}
                except (httpx.HTTPError,ValueError):return {}
            day_data=await optional('/api/day')
            mornings=await optional('/api/wakelog')
            from .events import normalize_events
            try:
                raw_events=await read_robot(client,'/api/events')
            except (httpx.HTTPError,ValueError):raw_events=[]
            uptime=status.get('uptime_s',0)
            if uptime<event_clock['uptime']:event_clock['boot']=str(uuid.uuid4())
            event_clock['uptime']=uptime
            put('devices','event-clock',event_clock)
            for event in normalize_events(raw_events,event_clock['boot'],stamp):
                with db:db.execute('INSERT OR IGNORE INTO robot_events VALUES(?,?,?,?)',(event['id'],stamp,event['kind'],json.dumps(event)))
            device_events=[json.loads(r[0]) for r in db.execute("SELECT payload FROM robot_events WHERE kind IN ('touch','device') ORDER BY at DESC LIMIT 40")]
            snapshot.update(online=True,updated_at=stamp,status=status,day=day_data.get('points',[]),mornings=mornings.get('mornings',[]),error='',sequence=snapshot['sequence']+1)
            snapshot['events']=device_events
            put('devices','robot',snapshot)
            env=status.get('environment',{})
            if env.get('valid') and 0<=env.get('age_s',-1)<=120:
                # One sample per UTC minute, regardless of connection retries.
                sid='robot:'+datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M')
                db.execute('INSERT OR IGNORE INTO environment_samples VALUES(?,?,?,?,?)',(sid,stamp,env.get('temperature'),env.get('humidity'),'robot'))
            for morning in snapshot['mornings']:
                if morning.get('ring_epoch',0)>0: put('alarm_sessions',str(morning['ring_epoch']),morning)
            db.commit()
        except (httpx.HTTPError,ValueError,TypeError,KeyError,AttributeError) as err:
            snapshot.update(online=False,error='Robot · '+link.failure(err),sequence=snapshot['sequence']+1)
    @asynccontextmanager
    async def lifespan(app):
        nonlocal press_lock,pairing_lock
        press_lock=asyncio.Lock()
        pairing_lock=asyncio.Lock()
        async with httpx.AsyncClient(timeout=4,transport=transport,follow_redirects=False,trust_env=False) as client:
            app.state.client=client
            async def poll():
                while True:
                    async with pairing_lock:await refresh(client)
                    await asyncio.sleep(2 if pairing else 15)
            task=asyncio.create_task(poll())
            yield
            task.cancel()
            with contextlib.suppress(asyncio.CancelledError): await task
        db.close()
    app=FastAPI(title='AubreeBOT local adapter',lifespan=lifespan)
    @app.middleware('http')
    async def boundaries(request:Request,call_next):
        if request.headers.get('host','') not in allowed_hosts:
            return JSONResponse({'detail':'Host not allowed'},status_code=403)
        if request.method in ('POST','PUT','DELETE'):
            if request.headers.get('origin') not in origins or request.headers.get('x-companion-action')!='1':
                return JSONResponse({'detail':'Same-origin action required'},status_code=403)
            if int(request.headers.get('content-length','0'))>16384:
                return JSONResponse({'detail':'Request too large'},status_code=413)
        response=await call_next(request)
        response.headers['X-Content-Type-Options']='nosniff'
        response.headers['Referrer-Policy']='same-origin'
        response.headers['X-Frame-Options']='DENY'
        if request.url.path.startswith('/api'): response.headers['Cache-Control']='no-store'
        return response
    @app.exception_handler(RequestValidationError)
    async def invalid(request,exc):
        return JSONResponse({'detail':'Invalid request. Check the fields.'},status_code=422)
    if pairing:
        app.post('/api/v1/usb/read')(usb.read)
        @app.post('/api/v1/connect')
        async def connect(body:link.Pair):
            nonlocal robot_url,auth,allow_heating
            async with pairing_lock:
                if robot_url:raise HTTPException(409,'Restart Connect.cmd to change devices.')
                robot_url,auth,initial=await link.probe(app.state.client,body)
                allow_heating=body.supervised
                snapshot.update(online=True,status=initial,updated_at=now(),error='')
            return {'connected':True}
        @app.post('/api/v1/disconnect')
        async def disconnect():
            nonlocal robot_url,auth,allow_heating
            async with press_lock,pairing_lock:
                robot_url=''
                auth=None
                allow_heating=False
                snapshot.update(online=False,status={},events=[],day=[],mornings=[],updated_at=None,error='Not paired')
            return {'connected':False}
    @app.get('/api/v1/robot/status')
    async def status():
        view={**snapshot,'heating_available':bool(robot_url and allow_heating),
            'pairing':pairing,'paired':bool(robot_url),'gateway':True}
        if not pairing or not robot_url:return view
        last=db.execute("SELECT at,payload FROM robot_events WHERE kind='heating_request' ORDER BY at DESC LIMIT 1").fetchone()
        if last and snapshot['online']:
            age=(datetime.now(timezone.utc)-datetime.fromisoformat(last[0])).total_seconds()
            n=snapshot['status'].get('node') or {}
            fresh=snapshot['updated_at']>last[0]
            observed=fresh and json.loads(last[1]).get('observed',False)
            if age<1200:
                view['status']={**snapshot['status'],'node':dict(n,press_allowed=False)}
                view['hold_s']=max(1,int(1200-age))
            if age<1200 and not observed and not (fresh and n.get('last_press_http') in (-1,409)):
                accepted=json.loads(last[1]).get('state')=='request_accepted'
                pending=dict(n,verdict='queued' if accepted else 'unknown',press_allowed=False,max_rise_c=None)
                view['outcome_unknown']=not accepted
                view['status']={**snapshot['status'],'node':pending}
        return view
    @app.get('/api/v1/environment/current')
    async def current(): return {'online':snapshot['online'],'updated_at':snapshot['updated_at'],**snapshot['status'].get('environment',{})}
    @app.get('/api/v1/environment/history')
    async def history(days:int=1):
        if days not in (1,7,30): raise HTTPException(422,'Choose 1, 7 or 30 days')
        cutoff=(datetime.now(timezone.utc)-timedelta(days=days)).isoformat()
        rows=db.execute('SELECT at,temperature t,humidity h,source FROM environment_samples WHERE at>=? ORDER BY at',(cutoff,)).fetchall()
        temperatures=[r['t'] for r in rows if r['t'] is not None]
        stats={'min':min(temperatures) if temperatures else None,'max':max(temperatures) if temperatures else None,'mean':sum(temperatures)/len(temperatures) if temperatures else None}
        sources={}
        for row in rows:sources[row['source']]=sources.get(row['source'],0)+1
        # Bound chart size; mean buckets retain recorded points only.
        step=max(1,len(rows)//500)
        points=[]
        for i in range(0,len(rows),step):
            group=rows[i:i+step]
            def mean(k):
                v=[r[k] for r in group if r[k] is not None]
                return sum(v)/len(v) if v else None
            points.append({'at':group[0]['at'],'t':mean('t'),'h':mean('h')})
        return {'points':points,'samples':len(rows),'bucket_samples':step,'stats':stats,'sources':sources}
    @app.get('/api/v1/alarm/history')
    async def alarms():return {'mornings':[json.loads(r[0]) for r in db.execute('SELECT payload FROM alarm_sessions ORDER BY at DESC LIMIT 31')]}
    @app.get('/api/v1/companion/profile')
    async def get_profile():return profile()
    @app.post('/api/v1/companion/pet')
    @app.post('/api/v1/events')
    async def pet(event:Event):
        eid=str(event.id)
        occurred=(event.at or datetime.now(timezone.utc)).astimezone(timezone.utc)
        if occurred>datetime.now(timezone.utc)+timedelta(minutes=5) or occurred.year<2000:
            raise HTTPException(422,'Event timestamp is outside the accepted range; check the device clock.')
        stamp=occurred.isoformat()
        reward_day=occurred.astimezone(ZoneInfo('Europe/London')).date().isoformat()
        exists=db.execute('SELECT 1 FROM robot_events WHERE id=?',(eid,)).fetchone()
        if not exists:
            with db:
                db.execute('INSERT INTO robot_events VALUES(?,?,?,?)',(eid,stamp,event.kind,json.dumps({'text':event.text,'source':'virtual'})))
                if event.kind in ('pet','chat'):
                    count=db.execute('SELECT COUNT(*) FROM friendship_events WHERE reward_day=?',(reward_day,)).fetchone()[0]
                    db.execute('INSERT INTO friendship_events VALUES(?,?,?,?)',(eid,stamp,reward_day,2 if count<20 else 0))
                p=profile()
                if reward_day<p['adopted']:
                    db.execute("UPDATE companion_profiles SET payload=? WHERE id='local'",(json.dumps({'adopted':reward_day}),))
        return profile()
    @app.get('/api/v1/diary/summary')
    async def summary():
        rows=db.execute('SELECT * FROM robot_events ORDER BY at DESC LIMIT 100').fetchall()
        return {'profile':profile(),'events':[dict(r) for r in rows]}
    @app.post('/api/v1/telemetry')
    async def telemetry(t:Telemetry):
        # Explicit operator ingestion; labelled separately from robot polling.
        with db:db.execute('INSERT OR IGNORE INTO environment_samples VALUES(?,?,?,?,?)',(str(t.id),now(),t.temperature,t.humidity,'operator'))
        return {'saved':True,'source':'operator'}
    async def dispatch(endpoint,payload):
        if not robot_url:raise HTTPException(409,'Robot not configured; nothing sent.')
        try:
            r=await app.state.client.post(robot_url+endpoint,json=payload,auth=auth,headers={'X-Aubree':'app'})
            if r.status_code==400:raise HTTPException(400,'Robot rejected the parameters.')
            if r.status_code==401:raise HTTPException(401,'Check the robot password.')
            if r.status_code in (403,409):
                raise HTTPException(409,'Device refused the command. Nothing will be retried.')
            r.raise_for_status()
            if endpoint=='/api/bot/press' and r.status_code!=202:
                raise HTTPException(502,'Unexpected response. Check the timer. No retry.')
            result=r.json()
            if result.get('success') is not True:raise HTTPException(409,'Robot did not accept the command.')
            return result
        except (httpx.HTTPError,ValueError):
            raise HTTPException(502,'Outcome uncertain. No retry was sent. Inspect the device before another request.')
    @app.post('/api/v1/heating/request')
    async def heating(body:Heat):
        if not robot_url or not allow_heating:raise HTTPException(409,'Supervised heating is disabled on the adapter. Nothing sent.')
        if not body.confirm:raise HTTPException(422,'Confirm a supervised single press.')
        async with press_lock:
            if not robot_url or not allow_heating:raise HTTPException(409,'Disconnected.')
            eid=str(body.id)
            if db.execute('SELECT 1 FROM robot_events WHERE id=?',(eid,)).fetchone():raise HTTPException(409,'This operation was already recorded; it will not be replayed.')
            recent=db.execute("SELECT at FROM robot_events WHERE kind='heating_request' ORDER BY at DESC LIMIT 1").fetchone()
            if recent and (datetime.now(timezone.utc)-datetime.fromisoformat(recent[0])).total_seconds()<(1200 if pairing else 600):raise HTTPException(409,'Wait and inspect the heater before another press.')
            try:s=await read_robot(app.state.client,'/api/status')
            except (httpx.HTTPError,ValueError):raise HTTPException(409,'Cannot verify current device permission; nothing sent.')
            n=s.get('node') or {}
            h=s.get('heating') or {}
            if n.get('last_press_http') not in (0,202):raise HTTPException(409,'Check the previous request on the device before proceeding.')
            if body.reheat != (n.get('state')=='REHEAT_NEEDED'):
                raise HTTPException(409,'Timer status changed. Inspect before proceeding.')
            if not (n.get('configured') is True and n.get('reachable') is True and n.get('press_allowed') is True and n.get('radiator_valid') is True and type(n.get('radiator_c')) in (float,int) and -40<=n['radiator_c']<=80 and isinstance(n.get('age_s'),(float,int)) and 0<=n['age_s']<=20 and n.get('verdict') in ('none','confirmed','no_rise') and h.get('auto_preheat') is False and h.get('control_enabled') is True and h.get('cooldown_s')==0 and h.get('presses_today',3) in (0,1,2) and h.get('press_allowed_now') is True):raise HTTPException(409,'The robot currently blocks heating. Nothing sent.')
            with db:db.execute('INSERT INTO robot_events VALUES(?,?,?,?)',(eid,now(),'heating_request',json.dumps({'state':'dispatching','previous':n['verdict']})))
            # Persist BEFORE sending. Even a timeout or crash cannot replay this ID.
            try:
                result=await dispatch('/api/bot/press',{'source':'reheat-confirm' if body.reheat else 'app'})
            except HTTPException as err:
                if err.status_code==409:
                    with db:db.execute("UPDATE robot_events SET kind='heating_denied' WHERE id=?",(eid,))
                raise
            with db:db.execute('UPDATE robot_events SET payload=? WHERE id=?',(json.dumps({**json.loads(db.execute('SELECT payload FROM robot_events WHERE id=?',(eid,)).fetchone()[0]),'state':'request_accepted','physical_state':'unknown'}),eid))
            return result
    async def require_automation_off(supervised=False):
        try:s=await read_robot(app.state.client,'/api/status')
        except (httpx.HTTPError,ValueError):raise HTTPException(409,'Cannot verify device automation; nothing sent.')
        if supervised and allow_heating and 'catch_me' in (s.get('alarm') or {}):
            return
        if s.get('heating',{}).get('auto_preheat') is not False:
            raise HTTPException(409,'Disable automatic preheat on the physical robot and verify its status before scheduling an alarm or changing preheat timing. Nothing sent.')
    @app.post('/api/v1/heating/switch')
    async def switch(body:Switch):
        async with press_lock:
            if body.enabled:
                if not allow_heating:raise HTTPException(409,'Supervised control is disabled.')
                await require_automation_off()
            return await dispatch('/api/settings',{'heat_control':body.enabled})
    @app.post('/api/v1/robot/drive')
    async def drive(body:Drive):
        return await dispatch('/api/drive',body.model_dump(exclude_none=True))
    @app.post('/api/v1/robot/floor')
    async def floor(body:Floor):
        return await dispatch('/api/floor',body.model_dump())
    @app.post('/api/v1/node/mode')
    async def node_mode(body:NodeMode):
        if not allow_heating:raise HTTPException(409,'Supervised control is disabled.')
        return await dispatch('/api/node/mode',body.model_dump())
    @app.post('/api/v1/robot/motor')
    async def motor(body:Move):
        nonlocal next_move
        if time.monotonic()<next_move:raise HTTPException(409,'Wait before another movement.')
        next_move=time.monotonic()+1
        return await dispatch('/api/motor',body.model_dump())
    @app.post('/api/v1/robot/stop')
    async def emergency():
        return await dispatch('/api/stop',{})
    @app.post('/api/v1/robot/expression')
    async def mood(body:Mood):
        return await dispatch('/api/expression',body.model_dump())
    @app.post('/api/v1/alarm/test')
    async def alarm_test():
        await require_automation_off()
        return await dispatch('/api/alarm/test',{})
    @app.post('/api/v1/alarm')
    async def alarm(body:Alarm):
        async with press_lock:
            await require_automation_off(supervised=True)
            prefs=body.settings
            if prefs:
                if prefs.auto_heat and not allow_heating:
                    raise HTTPException(409,'Enable supervised heating first.')
                # Never arm an old alarm time while changing a schedule.
                await dispatch('/api/settings',{**prefs.model_dump(exclude_none=True),'auto_heat':False})
            result=await dispatch('/api/alarm',body.model_dump(exclude={'settings'}))
            if prefs and prefs.auto_heat:
                await dispatch('/api/settings',{'auto_heat':True})
            return result
    @app.post('/api/v1/alarm/snooze')
    async def snooze(body:Snooze):return await dispatch('/api/alarm/snooze',body.model_dump())
    @app.post('/api/v1/alarm/stop')
    async def stop():return await dispatch('/api/alarm/stop',{})
    @app.post('/api/v1/alarm/cancel')
    async def cancel():return await dispatch('/api/alarm/cancel',{})
    @app.post('/api/v1/settings/device')
    async def device_settings(body:DeviceSettings):
        if body.auto_heat and not allow_heating:
            raise HTTPException(409,'Supervised control is disabled.')
        if body.preheat_minutes is not None or body.target_temperature is not None:
            await require_automation_off(supervised=True)
        return await dispatch('/api/settings',body.model_dump(exclude_none=True))
    @app.post('/api/v1/settings')
    async def prefs(body:Prefs):
        if body.low>=body.high:raise HTTPException(422,'Lower bound must be below upper bound')
        put('user_settings','local',body.model_dump());return {'saved':True}
    @app.get('/api/v1/settings')
    async def get_prefs():
        row=db.execute("SELECT payload FROM user_settings WHERE id='local'").fetchone()
        return json.loads(row[0]) if row else None
    @app.post('/api/v1/room/layout')
    async def room(body:Room):
        from .layout import validate
        layout=[p.model_dump() for p in body.layout]
        error=validate(layout,profile())
        if error:raise HTTPException(422,error)
        put('room_layouts','local',body.model_dump())
        for item in layout:put('inventory_items',item['id'],{'placed':True})
        return {'saved':True}
    @app.get('/api/v1/room/layout')
    async def get_room():
        row=db.execute("SELECT payload FROM room_layouts WHERE id='local'").fetchone()
        return json.loads(row[0]) if row else None
    @app.post('/api/v1/robot/pet')
    async def touch():
        return await dispatch('/api/pet',{})

    @app.post('/api/v1/voice/chat-text')
    async def chat(body:Chat):
        if os.getenv('AUBREE_CHAT_WITHOUT_TOOLS')!='1':
            raise HTTPException(409,'Connect a dedicated voice backend with ENABLE_TOOLS disabled first.')
        try:
            r=await app.state.client.post(voice_url+'/api/v1/debug/chat-text',json={'text':body.text},headers={'X-Device-Token':os.getenv('VOICE_DEVICE_TOKEN','')},timeout=45)
            r.raise_for_status()
            return {'reply':str(r.json().get('reply',''))[:2000]}
        except (httpx.HTTPError,ValueError):raise HTTPException(503,'The existing voice backend is unavailable. Your room still works offline.')
    @app.post('/api/v1/voice/say')
    async def say(body:Chat):return await dispatch('/api/say',{'text':body.text})
    @app.get('/api/v1/export')
    async def export():
        return {table:[dict(r) for r in db.execute(f'SELECT * FROM {table}')] for table in ('environment_samples','robot_events','alarm_sessions','companion_profiles','friendship_events','inventory_items','room_layouts','user_settings')}
    @app.websocket('/ws/robot')
    async def websocket(ws:WebSocket):
        if ws.headers.get('origin') not in origins or ws.headers.get('host','') not in allowed_hosts:
            await ws.close(code=1008);return
        await ws.accept()
        try:
            while True:
                await ws.send_json(await status())
                await asyncio.sleep(5)
        except (WebSocketDisconnect,RuntimeError):pass
    dist=Path(__file__).resolve().parents[1]/'dist'
    if dist.exists():app.mount('/',StaticFiles(directory=dist,html=True),name='web')
    return app

def app_factory():return create_app()
