import {useState,useEffect,useRef} from 'react'
import {createRoot} from 'react-dom/client'
import {Room,Icon,faces} from './Room'
import {sample,read,scenarios,Snapshot} from './state'
import type {Point} from './History'
import {lazy,Suspense} from 'react'
const History=lazy(()=>import('./History').then(m=>({default:m.History})))
import {Story} from './Story'
import './studio.css'
import './tide.css'
import {Controls} from './Controls'
import {Pair,type LinkInfo} from './Pair'
import './pair.css'
import {Alarm,type Device} from './Alarm'
import './morning.css'
const nav=['Home','Alarm','Insights']
const demo=new URLSearchParams(location.search).has('demo')
const ns=demo?'aubree.sim.':'aubree.robot.'
const pages=['Home','Environment','Diary','My Room','Settings','Alarm','Insights']
function saved<T>(key:string,initial:T){
 const pair=useState<T>(()=>{try{return JSON.parse(localStorage.getItem(ns+key)??'null')??initial}catch{return initial}})
 useEffect(()=>{try{localStorage.setItem(ns+key,JSON.stringify(pair[0]))}catch{}},[pair[0]])
 return pair
}
async function api(path:string,body?:object){
 if(demo)throw Error('Demo is isolated')
 const res=await fetch('/api/v1/'+path,{signal:AbortSignal.timeout(path.includes("chat")?48000:path==="heating/request"?16000:9000),cache:'no-store',...(body?{method:'POST',headers:{'Content-Type':'application/json','X-Companion-Action':'1'},body:JSON.stringify(body)}:{})})
 const data=await res.json()
 if(!res.ok)throw Error(typeof data.detail==='string'?data.detail:'Request failed')
 return data
}
const fmt=(n?:number|null)=>Number.isFinite(n)?Number(n).toFixed(1)+' °C':'—'
function App(){
 const [page,go]=useState('Home'),[mode,setMode]=useState('normal'),[modal,open]=useState(''),[message,say]=useState(''),[preview,show]=useState(''),[busy,lock]=useState(false)
 const [snap,set]=useState<Snapshot>(demo?sample('normal'):{online:false,status:{}} as Snapshot)
 const [world,travel]=saved('world-v2','tide'),[kept,keep]=saved('island',false)
 const [cape,saveCape]=saved('cape',false)
 const tide=world==='tide',cloud=world!=='cottage'
 const [scene,theme]=saved('skyLight-v2',demo?'day':'auto'),[prop,place]=saved('prop','none'),[events,log]=saved('events',[] as string[]),[rows,record]=saved('samples',[] as Point[])
 const [alarm,ring]=saved('alarm','07:30'),[speech,voice]=useState(''),[now,tick]=useState(Date.now())
 const [answer,respond]=useState(''),[note,tell]=useState(''),[chirp,sound]=saved('chime',false)
 const taps=useRef<number[]>([])
 function chime(){
  if(!chirp||!window.AudioContext)return
  const ctx=new AudioContext()
  ;[523,784].forEach((hz,i)=>{const o=ctx.createOscillator(),v=ctx.createGain(),t=ctx.currentTime+i*.085;o.frequency.value=hz;v.gain.setValueAtTime(.045,t);v.gain.exponentialRampToValueAtTime(.0001,t+.36);o.connect(v).connect(ctx.destination);o.start(t);o.stop(t+.38)})
  setTimeout(()=>ctx.close(),650)
 }
 const timer=useRef(0),dialog=useRef<HTMLDialogElement>(null)
 const add=(v:string)=>log(old=>[new Date().toLocaleString('en-GB')+' · '+v,...old].slice(0,150))
 function flash(v:string,face=''){say(v);show(face);clearTimeout(timer.current);timer.current=window.setTimeout(()=>{say('');show('');tell('')},4000)}
 function simulate(k:string){
  if(!demo)return
  setMode(k);set(sample(k));add('Scenario · '+k);show('');say('')
 }
 useEffect(()=>{
  const t=setInterval(()=>tick(Date.now()),2000)
  return ()=>clearInterval(t)
 },[])
 useEffect(()=>{
  if(demo)return
  let dead=false,t=0,last=''
  async function poll(){
   try{
    const s:Snapshot=await api('robot/status')
    if(dead)return
    tick(Date.now())
    const pending=Number(localStorage.getItem(ns+'pending'))
    if(pending&&s.online&&s.status.node&&!(s as Snapshot & LinkInfo).paired){
     if(Date.parse(s.updated_at)>pending&&(s.status.node.verdict==='watching'||[-1,409].includes(s.status.node.last_press_http)))localStorage.removeItem(ns+'pending')
     else if(Date.now()-pending<1200000){
      s.status.node={...s.status.node,verdict:'queued',last_press_http:0,max_rise_c:null,baseline:null,elapsed:null}
      s.heating_available=false
     }
    }
    const r=read(s),e=s.status.environment,n=s.status.node
    const label=(r.online?'Connected':'Offline')+' · '+r.result+(s.status.alarm?.ringing?' · Alarm ringing':'')
    if(label!==last){add(label);last=label}
    set(s)
    if(r.online)record(old=>{
     const at=Date.parse(s.updated_at)
     if(at<=(old.at(-1)?.at??0))return old
     return [...old,{at,room:r.room?e.temperature:null,rh:r.room?e.humidity:null,node:r.valid?n.radiator_c:null,press:r.linked?Number((s.status as Device).node.press_epoch)*1000||undefined:undefined}].slice(-5760)
    })
   }catch{if(!dead){set(x=>({...x,online:false}));if(last!=='Disconnected'){add('Disconnected');last='Disconnected'}}}
   if(!dead)t=window.setTimeout(poll,2000)
  }
  poll();return ()=>{dead=true;clearTimeout(t)}
 },[])
 useEffect(()=>{if(modal)dialog.current?.showModal();else dialog.current?.close()},[modal])
 const r=read(snap,demo?Date.parse(snap.updated_at):now),{environment:e,node:n,heating:h,alarm:a,state,expression}=snap.status
 const room=r.room?fmt(e.temperature):'—',rh=r.room?e.humidity+'%':'—'
 const hour=new Date().getHours()
 const art=cloud&&['snow','sunset'].includes(scene)?'day':scene==='auto'?(hour<7||hour>=20?'night':hour>=17&&!cloud?'sunset':'day'):scene
 const mapped=({shy:'cuddle',bashful:'shy',sleeping:'sleep',target_ok:'target_reached',wifi_ok:'connected',wifi_connecting:'connecting'} as Record<string,string>)[expression]??expression
 const device=snap.status as Device, p=device.proximity, node=device.node
 const reheat=r.linked&&node?.state==='REHEAT_NEEDED'
 const lead=device.heating?.preheat_minutes
 const before=a&&lead?(a.hour*60+a.minute+1440-lead)%1440:null
 const preheat=!r.online?'—':!h?.auto_preheat?'Off':before!=null&&a.enabled?[Math.floor(before/60),before%60].map(x=>String(x).padStart(2,'0')).join(':'):'Unscheduled'
 const mornings=(snap as Snapshot & {mornings?:{ring_epoch:number,response_s?:number,snoozes:number,end_method?:string,preheat_result?:string}[]}).mornings??[]
 const face=!demo&&r.online&&expression?(mapped==='cold'?'cuddle':mapped):!r.online?'sleepy':a?.ringing&&(!demo||mode==='alarm')?'waking':!r.valid||r.result==='No rise confirmed'?'sad':preview||(r.result==='Rise confirmed'?'heating':n.verdict==='watching'?'thinking':state?.toLowerCase()==='sleeping'?'sleep':['listening','speaking'].includes(state?.toLowerCase())?state.toLowerCase():r.room&&e.temperature<18?'cuddle':faces.includes(mapped)?mapped:'idle')
 const alarmLabel=demo?(mode==='alarm'?'Ringing':alarm||'Off'):!r.online||!a?'—':a.ringing?'Ringing':a.enabled?[a.hour,a.minute].map(x=>String(x).padStart(2,'0')).join(':'):'Off'
 function act(k:string){
  if(k==='Environment')k='Insights'
  if(k==='Pet'){chime();open('Companion');return}
  if(k==='Stroke')k='Pet'
  if(pages.includes(k)){show('');tell('');say('');go(k);window.scrollTo(0,0);return}
  if(k==='Telescope')k=tide?'Pip’s Point':'Windmill Island'
  if(k==='Lamp'){theme(art==='night'?'day':'night');chime();return}
  if(k==='Pet'||k==='Pip'){
   chime()
   const t=Date.now()
   taps.current=[...taps.current.filter(x=>t-x<5000),t]
   const many=taps.current.length>=3
   const bird=k==='Pip'
   add(bird?'Pip visited the window':'Petted Aubree on screen')
   flash('',bird?'curious':many?'mischievous':'shy')
   tell(bird?'Pip! My window buddy.':many?'Okay, now it tickles!':'Right behind the ears…')
   return
  }
  respond('')
  open(k)
 }
 async function submit(path:string,body:object,label:string){
  if(busy&&path!=='robot/stop')return
  lock(true)
  try{
   if(demo){
    if(path==='heating/request'){simulate('accepted');window.setTimeout(()=>setMode(old=>old==='accepted'?'watching':old),2500)}
    if(path==='alarm'&&'hour' in body&&'minute' in body)ring([body.hour,body.minute].map(x=>String(x).padStart(2,'0')).join(':'))
    if(path==='alarm/cancel')ring('')
    if(path==='alarm/test')simulate('alarm')
    if(path.startsWith('alarm/')&&path!=='alarm/test')simulate('normal')
    if(path==='voice/say'&&!('speechSynthesis' in window))label='Speech unavailable on this browser'
    if(path==='voice/say'&&'speechSynthesis' in window){const u=new SpeechSynthesisUtterance(speech);const v=speechSynthesis.getVoices().find(x=>x.localService);if(v){u.voice=v;speechSynthesis.speak(u)}else label='Voice preview · no local voice'}
   }else{
    await api(path,body)
    if(path==='heating/request'&&!link.pairing)localStorage.setItem(ns+'pending',String(Date.now()))
    if(path==='heating/request')set(s=>({...s,heating_available:false,status:{...s.status,node:{...s.status.node,verdict:'queued',last_press_http:0,max_rise_c:null,baseline:null,elapsed:null}}}))
   }
   add(label);flash(label,path==='voice/say'?'speaking':'');open('')
  }catch(err){if(path==='heating/request')set(s=>({...s,heating_available:false}));const msg=err instanceof Error?err.message:'Unknown outcome';add(msg);open('');flash(msg+' · No retry','sad')}finally{lock(false)}
 }
 useEffect(()=>{if(demo){set(sample(mode));if(mode==='watching'){say('');add('DHT22 · watching for a rise')}}},[mode])
 const check=r.valid&&Number.isFinite(node?.baseline_c??n?.baseline)&&['watching','confirmed','no_rise'].includes(n.verdict)
 const words=note||(!r.online?'I’m here offline.':a?.ringing?'Time to stretch!':!r.valid?'I can’t read the radiator.':r.result==='Rise confirmed'?'The radiator got warmer.':n.verdict==='watching'?'I’m watching the radiator.':n.verdict==='no_rise'?'Still no clear rise.':face==='sleep'?'Zzz…':face==='speaking'?'Let me tell you…':face==='listening'?'I’m listening.':!r.room?'Room reading missing.':e.temperature<18?'A little chilly in here.':e.humidity>65?'It feels damp today.':art==='night'?(tide?'The moon is up.':cloud?'The fireflies are awake.':'One more story?'):art==='snow'?'Snow on the window!':art==='sunset'?'Look at that golden light.':tide?'A boat on the horizon.':cloud?'I spy a little red windmill.':'A little sun on my ears.')
 async function ask(){
  if(busy||!speech.trim())return
  lock(true);respond('Thinking…')
  try{
   const reply=demo?(/heat|radiator/i.test(speech)?r.result+'. Check Environment for the evidence.':/room|humid|temp/i.test(speech)?'Room readings · '+room+' and '+rh+' RH.':/alarm|wake/i.test(speech)?'Your alarm · '+alarmLabel:'Try asking about the room, the radiator or your alarm.'): (await api('voice/chat-text',{text:speech})).reply
   respond(reply);add('Conversation · text');voice('')
  }catch{respond('Chat unavailable. Check the tool-free voice service.')}finally{lock(false)}
 }
 const extra=snap.status as Snapshot['status'] & {bot?:{ble_ready?:boolean,busy?:boolean},voice?:{phase?:string,backend_reachable?:boolean},proximity?:{available?:boolean,fresh?:boolean,distance_mm?:number}}
 const observed=(snap as Snapshot & {events?:{id:string,at:string,text:string}[]}).events??[]
 const journal=[...events,...observed.map(x=>new Date(x.at).toLocaleString('en-GB')+' · '+x.text)]
 const date=new Date(now).toLocaleDateString('en-GB',{weekday:'short',day:'numeric',month:'short'})
 const data=demo?(check?Array.from({length:8},(_,i)=>({at:Date.parse(snap.updated_at)-(7-i)*Number(n.elapsed)*60000/7,room:[20.6,20.6,20.7,20.6,20.7,20.8,20.7,20.8][i],rh:48,node:Number((21+Number(n.max_rise_c)*[0,.08,.23,.35,.56,.68,.91,1][i]).toFixed(1))})):[]):rows
 const request=<button className="primary" disabled={busy||!r.can} onClick={()=>act('Heating')}>{reheat?'Review reheat':'Heat room'}</button>
 const scenario=demo&&<select aria-label="Demo scenario" value={mode} onChange={x=>simulate(x.target.value)}>{scenarios.map(k=><option key={k}>{k}</option>)}</select>
 const sceneView=<Room tide={tide} cloud={cloud} words={words} scene={art} face={face} prop={prop} act={act}/>
 const link=snap as Snapshot & LinkInfo
 const links=!demo&&link.pairing&&!link.paired?<Pair api={api} done={()=>location.reload()}/>:!demo&&<section className="connectionStatus">
 <h2>Device connections</h2>
 <div className="line">Computer → Robot <b>{r.online?'Online':link.error||'Offline'}</b></div>
 <div className="line">Robot → HeaterNode <b>{r.linked?'Online':!r.online?'Unknown':n?.configured?'Unknown':'Not configured'}</b></div>
 <p>Supervised heating · {snap.heating_available?'enabled':'disabled'} {link.hold_s?' · Observation lock '+Math.ceil(link.hold_s/60)+' min':''}</p>
 {r.online&&!r.linked&&<p>{(n as typeof n & {detail?:string})?.detail||'No fresh node report'}</p>}
 {r.linked&&<p>Last node report · {n.age_s} s old at poll</p>}
 {r.online&&typeof h?.control_enabled==='boolean'&&<div className="line">Robot heat control · {h.control_enabled?'on':'off'}
 <button disabled={busy||(!h.control_enabled&&(!snap.heating_available||h.auto_preheat!==false))} onClick={()=>{const enabled=!h.control_enabled;if(window.confirm(enabled?'Enable the robot heating switch? This persists on the robot. No press will be sent.':'Disable future heating requests? This cannot cancel a timer already running.'))submit('heating/switch',{enabled,confirm:true},'Switch request accepted · check next reading')}}>{h.control_enabled?'Disable heat control':'Enable heat control'}</button></div>}
 {page==='Settings'&&link.paired&&<button disabled={busy} onClick={async()=>{try{await api('disconnect',{});location.reload()}catch{flash('Could not disconnect. Stop Connect.cmd.')}}}>Disconnect robot</button>}
 </section>
 return <div className={(page==='Home'?'front':'inside')+(tide?' seaside':'')}><header>
 <button className="logo" onClick={()=>act('Home')} aria-label="Aubree home"><img src={tide?"/blue-mark.svg":"/mark.svg"} alt=""/>aubree<span>.</span></button>
 <nav>{nav.map((x,i)=><button key={x} aria-current={page===x?'page':undefined} onClick={()=>act(x)}><Icon id={['home','alarm','environment'][i]}/>{x}</button>)}</nav>
 <div className="mode"><i/>{demo?'Demo · simulated':r.online?'Live · connected':'Live · offline'}{scenario}</div><button className="gear" aria-label="Settings" onClick={()=>act('Settings')}><Icon id="settings"/></button></header>
 <main key={page}>{page==='Home'?<div className="stage">{sceneView}

 <button className="readings" onClick={()=>act('Insights')}>
 <span><small>Room · DHT22</small><b>{r.valid?fmt(n.radiator_c):'—'}</b></span>
 <span><small>Robot {r.room&&!device.environment.calibrated?'· raw':'· corrected'}</small><b>{room}</b></span>
 <span><small>Humidity</small><b>{rh}</b></span></button>
 <div className="summary">
 <button onClick={()=>act('Insights')}><Icon id="heating"/><span><small>Heater · {r.linked?'online':r.online?'unreachable':'offline'}</small><b>{reheat?'Review timer':r.result}</b></span></button>{request}</div>
 {r.valid&&r.reason&&<small>{r.reason}</small>}
 <button className="summary" onClick={()=>act('Alarm')}><Icon id="alarm"/><span><small>Next alarm</small><b>{alarmLabel}</b></span><span><small>Preheat</small><b>{preheat}</b></span>→</button>
 {!r.online&&<button className="connectNow" onClick={()=>act('Settings')}>Connect Aubree →</button>}
 </div>:<><div className="title"><Icon id={['home','environment','diary','decorate','settings','alarm','environment'][pages.indexOf(page)]}/><h1>{page}</h1><span>{date}</span></div>
 {page==='Alarm'&&<Alarm key={String(r.online)} device={device} online={r.online} time={alarmLabel} demo={demo} busy={busy} submit={submit} allow={snap.heating_available}/>}
 {page==='Settings'&&links}
 {page==='Insights'&&<><section><h2>Morning Report</h2>{mornings.length?mornings.map(m=><p key={m.ring_epoch}>{new Date(m.ring_epoch*1000).toLocaleString('en-GB')} · {m.response_s!=null&&m.response_s>=0?m.response_s+' s':'No response recorded'} · {m.snoozes} snoozes · {m.end_method} · {m.preheat_result}</p>):<p>Your first recorded wake-up will appear here.</p>}<button onClick={()=>act('Diary')}>Open diary</button></section>
 <p>Room (DHT22) · {r.valid?node?.trend??'Trend unavailable':'No reading'} {r.valid&&node?.rate_c_min!=null?node.rate_c_min+' °C/min':''}</p>
 <div className="details"><section className="gauges"><h2>Robot sensor · SHT3X (corrected)</h2><strong>{room} &nbsp; {rh}</strong><p>{r.online?'Robot online':'Robot offline'} · {r.room?'Valid · '+e.age_s+' s old at poll':'No valid sample'}</p>
 <h2>Room · DHT22</h2><strong>{r.valid?fmt(n.radiator_c):'—'}</strong><p>{r.linked?'Node online':'Node unknown'} · {r.valid?'Valid · status '+n.age_s+' s old at poll':'No valid sample'}</p>
 Last poll {snap.updated_at?new Date(snap.updated_at).toLocaleString('en-GB'):'—'}</section>
 <section className="verify"><h2>{r.result}</h2><p>Node threshold +2 °C within 20 minutes</p>
 {['Baseline','Current rise','Peak rise','Elapsed','Last node response'].map((x,i)=><div className="line" key={x}>{x}<b>{[check?fmt(node.baseline_c??n.baseline):'—',check?fmt(n.radiator_c-Number(node.baseline_c??n.baseline)):'—',r.valid&&n.verdict!=='none'?fmt(n.max_rise_c):'—',check&&Number.isFinite(n.elapsed)?n.elapsed+' min':'—',r.linked&&n.last_press_http>0?'HTTP '+n.last_press_http:'—'][i]}</b></div>)}
 <p>{r.reason||'One press changes the timer setting.'}</p>{request}</section></div>
 <p>A queued request only reached the robot. Node HTTP 202 means accepted, not verified. Only the node can confirm a temperature rise. Other heat sources remain possible. Physical radiator trial pending.</p>
 <Suspense fallback="Loading readings…"><History baseline={check?n.baseline:null} rows={data} demo={demo}/></Suspense><h2>Event log</h2></>}
 {page==='Diary'&&cape&&<button className="souvenir" onClick={()=>act('Pip’s Point')}><img src="/headland.svg" alt=""/>Pip’s Point · View postcard ↗</button>}
 {page==='Diary'&&kept&&<button className="souvenir" onClick={()=>act('Windmill Island')}><img src="/art/cloud/island.webp" alt=""/>Windmill Island · View postcard ↗</button>}
 {page==='Diary'&&<Story events={journal} add={add}/>}
 {page==='Insights'&&<section>{journal.length?journal.slice(0,20).map((x,i)=><article key={i}>{x}</article>):'No events recorded yet.'}</section>}
 {page==='My Room'&&<><div className="destinations">{['tide','cloud','cottage'].map(w=><button key={w} aria-pressed={world===w} onClick={()=>{travel(w);theme('day')}}>{w==='tide'?'Seaside Studio':w==='cloud'?'Cloudpost Observatory':'Little Cottage'}</button>)}</div><div className='atelier'><div className="options">{(cloud?['auto','day','night']:['auto','day','sunset','night','snow']).map(k=><button key={k} aria-pressed={scene===k} onClick={()=>theme(k)}>{k!=='auto'&&<img alt="" src={tide?'/tide-'+k+'.svg':cloud?'/art/cloud/'+k+'.webp':'/art/scenes/scene-room-'+k+'.webp'}/>}{k}</button>)}</div>{sceneView}<div className="options">{['none','rabbit','black-cat','plant','books','flowers'].map(k=><button key={k} aria-pressed={prop===k} onClick={()=>place(k)}>{k!=='none'&&<img alt="" src={'/art/props/prop-'+k+'.png'}/>}{k}</button>)}</div></div></>}
 {page==='Settings'&&<section><button onClick={()=>act('My Room')}>Decorate my room</button>
 <h2>Device & network</h2>
 <p>{r.online?[device.firmware,device.wifi?.ip,device.wifi?.rssi!=null?device.wifi.rssi+' dBm':null].filter(Boolean).join(' · ')||'Unavailable':'Offline'}</p>
 <p>Room · raw {r.room?fmt(device.environment.raw_c):'—'} · offset {r.online?fmt(device.environment?.temperature_offset):'—'} · corrected {room}</p>
 {!demo&&r.online&&<>
 <form onSubmit={ev=>{ev.preventDefault();submit('settings/device',{temperature_offset:Number(new FormData(ev.currentTarget).get('offset'))},'Offset saved')}}><input aria-label="Temperature offset" name="offset" type="number" required min="-5" max="5" step=".1" defaultValue={device.environment?.temperature_offset??0}/><button>Apply offset</button></form>
 <form onSubmit={ev=>{ev.preventDefault();submit('settings/device',{target_temperature:Number(new FormData(ev.currentTarget).get('target'))},'Heating prompt saved')}}><label>Ask me about heating when I am 1 °C or more below <input aria-label="Comfort target" name="target" type="number" required min="10" max="26" step=".5" defaultValue={(h as {target_temperature?:number}|undefined)?.target_temperature??20}/> °C</label><button>Save</button></form>
 <p>Aubree asks at most once an hour and waits for three quick taps on the robot. Nothing is pressed without them.</p>
 <h2>Motion protection</h2><p>{p?.distance_mm??'—'} mm · baseline {p?.floor_mm??'—'} mm · {p?.motion_reason||p?.mode}</p>
 {['calibrate','floor_mode','verify_floor'].map((action,i)=><button key={action} disabled={busy||i===2&&!p?.floor_mode} onClick={()=>{if(i!==2||confirm('I tested stopping and range protection on a clear, level floor with no drops.'))submit('robot/floor',{action,enabled:i!==1||!p?.floor_mode},'Protection updated')}}>{['Recalibrate',p?.floor_mode?'Return to desk':'Use level floor','Verify floor'][i]}</button>)}
 <h2>HeaterNode</h2>{['manual','robot','local'].map(mode=><button key={mode} disabled={!r.linked||busy||!snap.heating_available} aria-pressed={mode===node?.mode} onClick={()=>submit('node/mode',{mode},'Mode requested')}>{mode}</button>)}
 </>}</section>}
 {page==='Settings'&&<section><h2>{r.online?'Connected':'Offline'} · {demo?'Simulator':'Robot'}</h2><p>Auto preheat {r.online&&h?.auto_preheat!=null?h.auto_preheat?'on':'off':'unknown'} · Presses today {r.online?h?.presses_today??'—':'—'} / 3 · 10 min cooldown</p><button onClick={()=>act('Alarm')}>Alarm · {alarmLabel}</button><button onClick={()=>act('Voice')}>Voice</button>
 <h2>Interaction</h2><button aria-pressed={chirp} onClick={()=>sound(!chirp)}>Touch chime · {chirp?'on':'off'}</button>
 {!demo&&<><button disabled={!r.online||busy} onClick={()=>submit('robot/pet',{},'Touch sent to Aubree')}>Pet physical robot</button><h2>Device signals</h2>
 {Object.entries({'Bluetooth':extra.bot?.ble_ready,'Voice service':extra.voice?.backend_reachable,'Proximity sensor':extra.proximity?.available}).map(([k,v])=><div className="line" key={k}>{k}<b>{!r.online||v==null?'Unknown':v?'Available':'Unavailable'}</b></div>)}
 <p>Voice · {r.online?extra.voice?.phase??'—':'—'}</p></>}
 {demo&&<><h2>OLED preview</h2><div className="options">{faces.map(k=><button key={k} onClick={()=>{simulate('normal');flash('',k);go('Home')}}>{k}</button>)}</div></>}</section>}</>}</main>
 <div role="status">{message&&<div className="toast">{message}</div>}</div>
 <dialog className={['Pip’s Point','Windmill Island'].includes(modal)?'postcard':''} ref={dialog} onCancel={()=>open('')}><div className="line"><h2>{modal}</h2><button onClick={()=>open('')}>Close</button></div>
 {modal==='Pip’s Point'&&<><img src="/headland.svg" alt="A red sailing boat passing a striped lighthouse"/><p>“Pip counts the boats from here. I count the flashes. We always lose track when the sun goes down.”</p><button className="primary" onClick={()=>{if(!cape){saveCape(true);add('Postcard · Pip’s Point')}open('');act('Diary')}}>{cape?'Open diary':'Keep in diary'}</button></>}
 {modal==='Windmill Island'&&<><img src="/art/cloud/island.webp" alt="A tiny red windmill, Pip at the mailbox and an airship moored above the clouds"/><p>“That’s Pip’s post office! Every morning, the first airship brings a letter from below the clouds.”</p><button className="primary" onClick={()=>{if(!kept){keep(true);add('Postcard · Windmill Island')}open('');act('Diary')}}>{kept?'Open diary':'Keep in diary'}</button></>}
 {modal==='Heating'&&<><p>{demo?'Simulation only.':'Supervised physical action.'} One press changes the timer setting. No automatic retry. Check the radiator before proceeding.</p><button className="primary" disabled={busy||!r.can} onClick={()=>submit('heating/request',{confirm:true,id:crypto.randomUUID?.()??'xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx'.replace(/[xy]/g,c=>{const n=crypto.getRandomValues(new Uint8Array(1))[0];return (c==='x'?n%16:8+n%4).toString(16)}),reheat},'Request accepted · unverified')}>{reheat?'Timer is OFF · confirm one press':'Confirm one press'}</button></>}
 {modal==='Companion'&&<><button onClick={()=>{act('Stroke');open('')}}>Pet on screen</button><button onClick={()=>act('Voice')}>Voice</button><button disabled={demo||!r.online||busy} onClick={()=>submit('robot/pet',{},'Touch sent')}>Pet robot</button>
 {!demo&&<Controls online={r.online} status={device} api={api}/>}</>}
 {modal==='Voice'&&<><p>{demo?'Local voice preview':'Speak through the robot'}</p><input aria-label="Words to speak" maxLength={250} value={speech} onChange={e=>voice(e.target.value)}/><button disabled={!speech.trim()||busy||!r.online} onClick={()=>submit('voice/say',{text:speech},'Voice requested')}>Speak</button><button disabled={!speech.trim()||busy||!r.online} onClick={ask}>Ask Aubree</button><p role="status">{answer}</p><small>{demo?'Local demo replies · room, radiator or alarm':'Chat uses the configured voice backend. Text is sent when you ask.'}</small></>}</dialog></div>
}
createRoot(document.getElementById('root')!).render(<App/>)
if(import.meta.env.PROD&&'serviceWorker' in navigator)navigator.serviceWorker.register('/sw.js')
