#pragma once
// Mobile-first dashboard, served from flash. Talks only to the REST API of this robot.
#include <Arduino.h>

static const char DASHBOARD_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Companion Robot</title>
<style>
:root{--bg1:#141827;--bg2:#1d1830;--card:#222842;--card2:#2a3152;--ink:#f3f4fb;--mut:#9aa3c0;--acc:#ffb86b;--acc2:#ff8fa3;--ok:#6ee7a8;--bad:#ff7a85;--line:#343c61}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0;font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;color:var(--ink);background:linear-gradient(160deg,var(--bg1),var(--bg2)) fixed;min-height:100vh;padding-bottom:84px}
header{padding:18px 16px 6px;display:flex;align-items:center;gap:14px;max-width:720px;margin:auto}
.face{width:78px;height:54px;border-radius:18px;background:#05060b;border:2px solid #3a4268;display:flex;align-items:center;justify-content:center;gap:12px;box-shadow:0 6px 18px #0006,inset 0 0 14px #4a5ad855;flex:none}
.face i{width:15px;height:21px;border-radius:9px;background:#e9f3ff;display:block;animation:blink 4.5s infinite;transform-origin:center}
.face.sleeping i{height:4px;border-radius:4px;animation:none;margin-top:8px}
.face.happy i,.face.excited i{height:10px;border-radius:10px 10px 0 0;animation:none;background:none;border-top:5px solid #e9f3ff;width:19px}
.face.alarm i{animation:shake .25s infinite}
.face.thinking i{transform:translateY(-3px)}
@keyframes blink{0%,92%,100%{transform:scaleY(1)}95%{transform:scaleY(.1)}}
@keyframes shake{0%,100%{transform:translateX(-2px)}50%{transform:translateX(2px)}}
h1{font-size:21px;margin:0;letter-spacing:.2px}.sub{color:var(--mut);font-size:13px;margin-top:3px}
main{padding:10px 12px 20px;display:grid;gap:14px;max-width:720px;margin:auto}
.card{background:linear-gradient(180deg,var(--card),#1f2540);border:1px solid var(--line);border-radius:20px;padding:16px;box-shadow:0 8px 24px #0004}
.card h2{font-size:13px;margin:0 0 12px;color:var(--mut);font-weight:700;text-transform:uppercase;letter-spacing:.09em}
.big{font-size:54px;font-weight:800;line-height:1;background:linear-gradient(90deg,var(--acc),var(--acc2));-webkit-background-clip:text;background-clip:text;color:transparent}
.row{display:flex;gap:10px;flex-wrap:wrap;align-items:center}
button{border:0;border-radius:14px;padding:13px 16px;font-size:15px;font-weight:600;background:var(--card2);color:var(--ink);min-width:64px;cursor:pointer;transition:transform .08s,filter .15s;border:1px solid var(--line)}
button:active{transform:scale(.95);filter:brightness(1.2)}
button.acc{background:linear-gradient(135deg,var(--acc),var(--acc2));color:#2a1200;font-weight:800;border:0}
button.stop{background:var(--bad);color:#fff;font-weight:800;width:100%;padding:16px;font-size:18px;border:0;border-radius:16px;box-shadow:0 6px 20px #ff7a8566}
#stopbar{position:fixed;left:0;right:0;bottom:0;padding:10px 12px calc(10px + env(safe-area-inset-bottom));background:linear-gradient(0deg,#0b0d16ee 60%,#0b0d1600);z-index:5}
#stopbar .in{max-width:720px;margin:auto}
input,select{background:#12162a;color:var(--ink);border:1px solid var(--line);border-radius:12px;padding:11px;font-size:15px}
input[type=number]{width:84px}
label{display:flex;align-items:center;gap:10px;font-size:14px;line-height:1.3}
input[type=checkbox]{appearance:none;-webkit-appearance:none;width:44px;height:26px;border-radius:99px;background:#39426b;position:relative;flex:none;padding:0;border:0;transition:background .2s}
input[type=checkbox]::after{content:"";position:absolute;top:3px;left:3px;width:20px;height:20px;border-radius:50%;background:#fff;transition:left .2s}
input[type=checkbox]:checked{background:var(--ok)}input[type=checkbox]:checked::after{left:21px}
input[type=range]{width:100%;accent-color:var(--acc2)}
.pill{display:inline-block;padding:3px 10px;border-radius:99px;font-size:12px;background:var(--card2)}
.ok{color:var(--ok)}.bad{color:var(--bad)}.mut{color:var(--mut)}
.pad{display:grid;grid-template-columns:repeat(3,1fr);gap:10px}.pad button{padding:18px 0;font-size:18px}
canvas{width:100%;height:140px;margin-top:10px;border-radius:12px;background:#12162a}
#log{font:12px ui-monospace,Consolas,monospace;max-height:220px;overflow:auto;white-space:pre-wrap;color:var(--mut)}
.kv{display:grid;grid-template-columns:auto 1fr;gap:6px 14px;font-size:14px}
#moods button{padding:10px 14px;border-radius:99px;text-transform:capitalize}
#toast{position:fixed;left:50%;bottom:92px;transform:translateX(-50%);background:#000d;backdrop-filter:blur(6px);padding:11px 18px;border-radius:14px;display:none;z-index:9;max-width:90%;text-align:center}
</style></head><body>
<header><div class="face" id="face"><i></i><i></i></div><div><h1>Companion Robot</h1><div class="sub" id="state">connecting...</div></div></header>
<main>

<section class="card"><h2>&#127777; Room (robot sensor)</h2>
<div class="row"><div class="big" id="temp">--</div><div><div id="hum" class="mut">--</div><div id="envnote" class="mut"></div></div></div>
<div class="kv" style="margin-top:8px"><span class="mut">Comfort</span><span id="comfort">--</span><span class="mut">Trend</span><span id="trend">--</span><span class="mut">Heater check</span><span id="hcheck">--</span><span class="mut">Bond</span><span id="bond">--</span></div>
<canvas id="chart" width="640" height="140"></canvas></section>

<section class="card"><h2>&#128293; Heater node</h2>
<div class="kv"><span class="mut">Link</span><span id="ndl">--</span><span class="mut">Radiator</span><span id="ndr">--</span><span class="mut">Heat check</span><span id="ndv">--</span></div>
<div class="mut" style="font-size:12px;margin-top:6px">A press the node accepted is not proof of heat. Only the radiator temperature rise counts.</div></section>

<section class="card"><h2>&#128065; Proximity (laser)</h2>
<div class="kv"><span class="mut">Sensor</span><span id="pxs">--</span><span class="mut">Distance</span><span id="pxd">--</span></div>
<div class="row" style="margin-top:8px"><label><input type="checkbox" id="pxg" onchange="setS({greet_on:this.checked})"> greet when someone walks up (not 22:00-07:00)</label></div>
<div class="row"><label><input type="checkbox" id="pxw" onchange="setS({wake_confirm:this.checked})"> alarm: walking up to me also stops it (touch/web always work)</label></div>
<div class="mut" style="font-size:12px;margin-top:6px">Obstacle stop only protects short forward drives. It is not a cliff sensor.</div></section>

<section class="card"><h2>&#9200; Alarm</h2>
<div class="row"><input type="time" id="al" oninput="alDirty=true" onchange="alDirty=true"><label><input type="checkbox" id="alon" onchange="alDirty=true"> on</label><button class="acc" onclick="saveAlarm()">Save</button></div>
<div class="row" style="margin-top:8px"><button onclick="post('/api/alarm/snooze',{minutes:5})">Snooze 5</button><button onclick="post('/api/alarm/stop')">Stop ringing</button><button onclick="post('/api/alarm/test')">Test ring</button></div>
<div class="mut" id="alnote" style="margin-top:6px"></div></section>

<section class="card"><h2>&#127968; Heating control</h2>
<div class="kv"><span>Bluetooth</span><span id="ble">--</span><span>Last press</span><span id="press">--</span><span>Today</span><span id="presses">--</span></div>
<div class="row" style="margin-top:10px"><label><input type="checkbox" id="heatctl" onchange="setS({heat_control:this.checked})"> heating control enabled</label></div>
<div class="row"><label><input type="checkbox" id="autoheat" onchange="setS({auto_heat:this.checked})"> automatic preheat before alarm</label></div>
<div class="row" style="margin-top:6px"><label>target <input type="number" id="tgt" step="0.5" min="10" max="26"> &deg;C</label><label>lead <input type="number" id="lead" min="5" max="180"> min</label><button onclick="setS({target_temperature:+tgt.value,preheat_minutes:+lead.value})">Save</button></div>
<div class="row" style="margin-top:10px"><button class="acc" onclick="pressBot()">Press heater button</button><button onclick="post('/api/bot/scan')">Scan</button></div>
<div class="mut" style="margin-top:6px;font-size:12px">The robot can only confirm that the Bot answered. It cannot see whether the heater is on, so it watches the room: "Heater check" above is its guess from the temperature.</div></section>

<section class="card"><h2>&#128663; Move</h2>
<div class="pad"><span></span><button onclick="mv('forward')">&#9650;</button><span></span>
<button onclick="mv('left')">&#9664;</button><button onclick="mv('wiggle')">~</button><button onclick="mv('right')">&#9654;</button>
<span></span><button onclick="mv('backward')">&#9660;</button><span></span></div>
<div class="row" style="margin-top:8px"><label><input type="checkbox" id="inva" onchange="setS({invert_a:this.checked})"> reverse motor A</label><label><input type="checkbox" id="invb" onchange="setS({invert_b:this.checked})"> reverse motor B</label></div>
<p style="opacity:.7;font-size:13px;margin:6px 0 0">If &#9650; makes one wheel spin backwards, tick that motor, then press &#9650; again.</p></section>

<section class="card"><h2>&#128150; Mood</h2><div class="row" id="moods"></div>
<div class="row" style="margin-top:10px"><label>volume <input type="range" id="vol" min="0" max="85" onchange="setS({volume:+this.value})"></label></div></section>

<section class="card"><h2>&#9881; System</h2><div class="kv" id="sys"></div></section>
<section class="card"><h2>&#128221; Events</h2><div id="log"></div></section>
</main><div id="stopbar"><div class="in"><button class="stop" onclick="post('/api/stop')">&#9632; STOP</button></div></div><div id="toast"></div>
<script>
const $=id=>document.getElementById(id);
function toast(t){const e=$('toast');e.textContent=t;e.style.display='block';clearTimeout(e._t);e._t=setTimeout(()=>e.style.display='none',2500)}
async function post(u,b){try{const r=await fetch(u,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(b||{})});const j=await r.json();toast(j.message||(j.success?'OK':'Failed'));refresh();return j}catch(e){toast('No connection')}}
function mv(d){post('/api/motor',{direction:d,duration_ms:600})}
function setS(o){post('/api/settings',o)}
let alDirty=false;
async function saveAlarm(){const v=$('al').value.split(':');if(!$('alon').checked){await post('/api/alarm/cancel');alDirty=false;return refresh()}if(v.length<2||v[0]===''){toast('Pick a time first');return}await post('/api/alarm',{hour:+v[0],minute:+v[1]});alDirty=false;refresh()}
function pressBot(){if(confirm('Press the heater button once? Pressing again may change the heater timer.'))post('/api/bot/press',{source:'dashboard'})}
['happy','excited','sleepy','sleeping','surprised','shy','cold','thinking','heating','target_ok','wifi_ok','curious','content','angry','sad','waking','gentle','mischievous','annoyed','bashful'].forEach(m=>{const b=document.createElement('button');b.textContent=m;b.onclick=()=>post('/api/expression',{expression:m});$('moods').appendChild(b)});
let first=true;
function draw(h){const c=$('chart'),x=c.getContext('2d');x.clearRect(0,0,c.width,c.height);if(!h.length){x.fillStyle='#8b93a7';x.fillText('history fills in once per minute',10,20);return}
const t=h.map(p=>p.t),mn=Math.min(...t)-0.5,mx=Math.max(...t)+0.5,W=c.width,H=c.height;x.strokeStyle='#2a3145';for(let i=0;i<4;i++){x.beginPath();x.moveTo(0,i*H/4);x.lineTo(W,i*H/4);x.stroke()}
x.strokeStyle='#ffb347';x.lineWidth=3;x.beginPath();h.forEach((p,i)=>{const X=h.length<2?W/2:i*W/(h.length-1),Y=H-(p.t-mn)/(mx-mn)*H;i?x.lineTo(X,Y):x.moveTo(X,Y)});x.stroke();
x.fillStyle='#8b93a7';x.font='20px sans-serif';x.fillText(mx.toFixed(1)+'°',4,20);x.fillText(mn.toFixed(1)+'°',4,H-6)}
async function refresh(){try{
const s=await (await fetch('/api/status')).json();
$('face').className='face '+String(s.state).toLowerCase();$('state').textContent=s.state+' · '+(s.wifi.connected?'Wi-Fi '+s.wifi.rssi+' dBm':'Wi-Fi offline')+' · '+(s.time_valid?s.local_time:'time not synced');
const e=s.environment;$('temp').textContent=e.valid?e.temperature.toFixed(1)+'°':'--';$('hum').textContent=e.valid?e.humidity.toFixed(0)+'% RH':'sensor: '+e.error;
$('envnote').textContent=e.valid?'':'automatic heating blocked';
const n=s.insight;if(n){$('comfort').textContent=n.comfort+(n.comfort_score>=0?' ('+n.comfort_score+'/100)':'')+' · air '+n.humidity_class;
$('trend').textContent=n.trend_c_per_hour===null?'collecting...':(n.trend_c_per_hour>0?'+':'')+n.trend_c_per_hour.toFixed(2)+' °C/h';
const hc=n.heater_check;$('hcheck').textContent=hc.verdict+(hc.rise_c!==null&&hc.verdict!=='none'?' · '+(hc.rise_c>=0?'+':'')+hc.rise_c.toFixed(1)+'°C in '+Math.round(hc.elapsed_s/60)+' min':'')+(hc.timer_ended?' · timer over':'')+' (inferred)';
$('bond').textContent='\u2665'.repeat(Math.round(n.bond/20))+'\u2661'.repeat(5-Math.round(n.bond/20))+' '+n.bond;}
const a=s.alarm;if(first||!alDirty){$('al').value=String(a.hour).padStart(2,'0')+':'+String(a.minute).padStart(2,'0');$('alon').checked=a.enabled}
$('alnote').textContent=(a.ringing?'RINGING. ':'')+(a.snoozed?'Snoozed. ':'')+(a.next?'Next: '+a.next:'')+' · preheat: '+a.preheat_note;
const b=s.bot;$('ble').textContent=(b.mac||'no MAC saved')+' · '+b.activity;$('press').textContent=b.press_state+(b.detail?' — '+b.detail:'');$('presses').textContent=s.heating.presses_today+' / '+s.heating.max_per_day+(s.heating.cooldown_s?' · cooldown '+s.heating.cooldown_s+' s':'');
if(s.node){$('ndl').textContent=!s.node.configured?'not configured (BLE Bot in use)':(s.node.reachable?'online':'offline: '+s.node.detail);$('ndr').textContent=s.node.radiator_c==null?'no data':s.node.radiator_c+' C';$('ndv').textContent=s.node.verdict+' (max rise '+s.node.max_rise_c+' C)'}
if(s.proximity){$('pxs').textContent=s.proximity.available?(s.proximity.fresh?'VL53L0X ok':'no fresh reading'):'not available - no obstacle protection';$('pxd').textContent=s.proximity.distance_mm==null?'--':(s.proximity.distance_mm>=2000?'nothing in range':s.proximity.distance_mm+' mm')+(s.proximity.present?' (someone here)':'')}
if(first&&s.proximity){$('pxg').checked=s.proximity.greet_on;$('pxw').checked=s.proximity.wake_confirm}
if(first){$('heatctl').checked=s.heating.control_enabled;$('autoheat').checked=s.heating.auto_preheat;$('tgt').value=s.heating.target_temperature;$('lead').value=s.heating.preheat_minutes;$('vol').value=s.audio.volume;if(s.motor_invert){$('inva').checked=s.motor_invert.a;$('invb').checked=s.motor_invert.b}first=false}
$('sys').innerHTML=['firmware',s.firmware,'IP',s.wifi.ip,'backend',s.voice.backend_reachable?'<span class=ok>reachable</span>':'<span class=bad>not reachable</span>','voice',s.voice.phase,'motor',s.motor,'uptime',s.uptime_s+' s','heap',s.free_heap+' B','reset',s.reset_reason,'audio underruns',s.audio.underruns].map((v,i)=>'<span'+(i%2?'':' class=mut')+'>'+v+'</span>').join('');
const ev=await (await fetch('/api/events')).json();$('log').textContent=ev.map(x=>(x.e?'!! ':'   ')+x.t+'s ['+x.tag+'] '+x.msg).reverse().join('\n');
const h=await (await fetch('/api/history')).json();draw(h.points);
}catch(err){$('state').textContent='robot not reachable'}}
refresh();setInterval(refresh,3000);
</script></body></html>)HTML";
