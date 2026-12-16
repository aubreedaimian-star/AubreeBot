#pragma once
// Mobile-first dashboard, served from flash. Talks only to the REST API of this robot.
#include <Arduino.h>

static const char DASHBOARD_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover"><meta name="theme-color" content="#faf6e9"><link rel="manifest" href="/aubree.webmanifest"><link rel="apple-touch-icon" sizes="180x180" href="/aubree-180.png"><link rel="icon" href="/aubree-192.png">
<meta name="mobile-web-app-capable" content="yes"><meta name="apple-mobile-web-app-capable" content="yes"><meta name="apple-mobile-web-app-title" content="Aubree"><meta name="apple-mobile-web-app-status-bar-style" content="default">
<title>Aubree · Robot</title>
<style>
:root{--ink:#243e3c;--sea:#235c53;--line:#d9d8c8;--paper:#faf6e9;--mut:#526863;--red:#ad392a}
*{box-sizing:border-box}body{margin:0;background:var(--paper);color:var(--ink);font:15px/1.45 system-ui,sans-serif}header{position:sticky;top:0;background:var(--paper);z-index:4;border-bottom:1px solid var(--line)}
.bar,main{width:min(1200px,92%);margin:auto}.bar,.row,nav,.between,.logo,.stats{display:flex;align-items:center;gap:10px}.bar{padding:12px 0}.logo{font:900 33px Georgia;letter-spacing:-2px;gap:4px;margin-right:auto}.logo svg{width:44px}.logo b{color:#db643a}
button,input,select{font:inherit;color:inherit;background:#fffdf6;border:1px solid #cecfbe;padding:10px 14px;border-radius:12px;min-height:44px;max-width:100%;accent-color:var(--sea)}
button,summary{cursor:pointer;font-weight:650;touch-action:manipulation}button:active{transform:translateY(2px)}button:disabled{opacity:.49;cursor:default}button:hover:not(:disabled){border-color:var(--sea)}:focus-visible{outline:3px solid #c76425;outline-offset:2px}
.stop,.acc{background:var(--sea);color:white;border-color:transparent}.stop{background:var(--red);font-weight:800;padding:9px 20px}.stop:before{content:'';display:inline-block;width:10px;height:10px;background:white;border-radius:2px;margin-right:8px}
#link{font-size:13px;font-weight:650;margin-right:10px}#link:before{content:'';display:inline-block;background:#b14d30;width:8px;height:8px;margin-right:7px;border-radius:50%}#link.up:before{background:#388063}
main{display:grid;grid-template-columns:1.32fr 1fr;gap:4%;padding:34px 0 60px;align-items:start}article,aside{min-width:0}
.scene{position:relative;overflow:hidden;border:1.6px solid var(--ink);border-radius:24px;background:#abd9eb}.scene>svg{display:block;width:100%}#pet{display:block;position:absolute;left:34%;bottom:11%;width:32%;padding:0;border:0;background:none}#pet svg{width:100%;display:block}#pet:disabled{opacity:1}
#eyes{transform-origin:200px 225px;animation:blink 5s infinite}#lids{display:none}.sleep #eyes{display:none}.sleep #lids{display:block}@keyframes blink{0%,93%,100%{transform:scaleY(1)}96%{transform:scaleY(.08)}}@media(prefers-reduced-motion:reduce){#eyes{animation:none}}
.between{justify-content:space-between;flex-wrap:wrap}.row{flex-wrap:wrap}h1,h2{font:700 26px/1.12 Georgia,serif;margin:0 0 12px;letter-spacing:-.6px}h1{font-size:34px;margin:0}p{margin:9px 0 15px}.mut,small,p,#state{color:var(--mut);font-size:14px}.caption{margin:16px 0}.stats{border-block:1px solid var(--line);padding:20px 0;margin:20px 0;gap:0}.stats>div{flex:1;padding-left:5%;border-left:1px solid var(--line)}.stats>div:first-child{padding-left:0;border:0}.stats b{display:block;font:700 clamp(22px,2.45vw,34px) Georgia;margin-top:4px;letter-spacing:-1px}
nav{gap:0;border-bottom:1px solid var(--line);margin-bottom:22px}nav button{flex:1;border:none;background:none;padding:8px 0 13px;font-size:15px;border-radius:0;color:var(--mut)}nav [aria-pressed=true]{color:var(--sea);box-shadow:inset 0 -3px}
section{margin-bottom:24px}section+section,details{border-top:1px solid var(--line);padding-top:18px}details{margin-top:14px}summary{min-height:40px}label{display:flex;align-items:center;gap:8px;min-height:44px}input[type=checkbox]{width:20px;height:20px;min-height:20px;flex:none}input[type=range]{flex:1;width:100px;padding:0}input[type=number]{width:82px}input{font-size:16px}
.pad{width:min(310px,100%);display:grid;grid-template-columns:repeat(3,1fr);gap:7px;margin:15px auto}.pad button{font-size:22px;padding:6px 0;min-height:51px;border-radius:16px;background:#e1ebde;border-color:#bbcebe}.pad button:nth-child(5){background:#ffdb9b;border-color:#dfbc7f;font-size:14px}
#moods{display:grid;grid-template-columns:repeat(3,1fr);gap:7px}#moods button{padding:8px 2px;font-size:14px;text-transform:capitalize}#moods .current{color:white;background:var(--sea)}
.kv{display:grid;grid-template-columns:auto 1fr;gap:8px 16px;margin-bottom:15px;overflow-wrap:anywhere}.kv>:nth-child(even){text-align:right}.kv>:nth-child(odd){color:var(--mut)}
canvas{width:100%;height:116px}#log{font:12px/1.6 monospace;white-space:pre-wrap;overflow-wrap:anywhere;max-height:250px;overflow:auto}
#toast:not(:empty){position:fixed;bottom:calc(16px + env(safe-area-inset-bottom));left:50%;transform:translateX(-50%);z-index:6;color:white;background:#213d3c;border-radius:15px;width:max-content;max-width:92vw;padding:12px 18px}
#notice:not(:empty){padding:10px 12px;background:#ffe3cc;color:#803120;margin-bottom:12px;border-radius:10px}#notice button{margin-left:10px}#reason{color:#854120}a{color:var(--sea);font-weight:700}
@media(max-width:820px){main{display:block;padding:14px 0 50px;width:min(94%,570px)}.bar{padding:8px 0;gap:6px}.logo{font-size:26px}.logo svg{width:34px}.stop{padding:8px 12px}#link{margin:0 4px;font-size:12px}h1{font-size:25px}h2{font-size:23px}.caption{margin:10px 0}.stats{margin:12px 0 8px;padding:12px 0}.stats b{font-size:23px}.stats small{font-size:12px}.scene{border-radius:18px}nav{margin:4px 0 14px}nav button{font-size:14px}.pad{gap:5px;margin:9px auto}.pad button{min-height:44px}.caption button{padding:8px 12px}#state{font-size:13px}#moods button{font-size:13px}.stats>div{padding-left:3%}section{margin-bottom:16px}}
header{padding-top:env(safe-area-inset-top)}body{padding-bottom:env(safe-area-inset-bottom)}
.pad button{touch-action:none;-webkit-touch-callout:none;-webkit-user-select:none;user-select:none}
button.held,.pad button.held{background:var(--sea);color:white}
#driveNote{display:block;min-height:1.6em;color:var(--sea);font-weight:bold}
#signin{margin:8vh auto;width:min(88%,380px);text-align:center}
#signin:not([hidden])~header,#signin:not([hidden])~main{display:none}
#signin input{width:100%;font-size:17px;padding:14px;margin:8px 0}
#signin img{border-radius:24%;width:96px}
#signin button{width:100%}
.guards{display:flex;gap:8px;margin:12px 0 4px}.guards button{display:flex;flex:1;gap:5px;justify-content:space-between;align-items:center;font-size:14px;padding:8px;min-height:44px}
.guards button:after{content:"";width:32px;height:19px;border-radius:14px;background:radial-gradient(circle at 9px 50%,white 6px,transparent 7px),#976458;flex:none}
.guards button[aria-checked=true]:after{background:radial-gradient(circle at 23px 50%,white 6px,transparent 7px),var(--sea)}
.guards button:disabled:after{opacity:.4}
#guardWarning{font-weight:bold;color:var(--red);margin:6px 0}
#morning{padding:12px 0;color:var(--sea);border-top:1px solid var(--line)}#report{white-space:pre-line}#prefs{padding:4px 9px}#panels [hidden],nav [hidden]{display:none}
@media(max-width:470px){.logo svg{display:none}.bar{gap:4px}.logo{font-size:23px}.stats{margin:4px 0}.caption{margin:6px 0}}
</style></head>
<body><form hidden id="signin" method="post"><img src="/aubree-180.png" alt=""><h1>Hello, Aubree</h1>
<p id="feedback" role="status"></p><label for="pw">Robot password · companion</label>
<input type="password" id="pw" autocomplete="current-password" required maxlength="128" placeholder="WEB_PASSWORD"><button class="acc">Connect</button>
<p>Use WEB_PASSWORD from the robot’s secrets.h. ROBOT_AP_PASSWORD is only for Wi-Fi.</p></form><header><div class="bar"><div class="logo"><svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 90 86" fill="none" stroke="#263644" stroke-width="4" stroke-linecap="round" stroke-linejoin="round">
<path d="M13 40Q9 16 23 19L30 33H60L67 18Q81 14 76 39M53 28L51 12" fill="#acdff2"/>
<path d="M27 12L59 7L60 14L29 18Z" fill="#465b68"/><path d="M32 24Q44 33 53 22" stroke="#eb9642"/>
<rect x="3" y="41" width="84" height="29" rx="8" fill="#526673"/>
<rect x="11" y="29" width="68" height="50" rx="12" fill="#b4e1f1"/>
<rect x="22" y="39" width="46" height="28" rx="7" fill="#112534"/>
<path d="M31 54q4-10 9 0m10 0q5-10 9 0" stroke="#63effb" stroke-width="3.6"/></svg>
<span>aubree<b>.</b></span></div><span id="link" role="status">Checking</span><button id="prefs" aria-label="Settings" onclick="choose(4)">⚙</button><button class="stop" onclick="stopNow()">STOP</button></div></header>
<main><article>
<div id="notice" role="alert"></div>
<div class="scene"><svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1600 900">
<defs>
<clipPath id="view"><rect x="256" y="-210" width="1088" height="715" rx="126"/></clipPath>
<path id="cloud" d="M0 52q8-25 43-22q19-51 75-17q40-9 57 24q47-6 62 15Z" fill="#fffdf2"/>
<path id="bird" d="M0 0q12-4 20 9q5-15 19-15" fill="none" stroke="#324749" stroke-linecap="round" stroke-width="3"/>
<g id="leaf"><path d="M0 0Q-45-85-120-55Q-99 28 0 0" fill="#488375"/><path d="M0 0L-88-41" fill="none" stroke="#285c54" stroke-width="3"/></g>
<g id="rib"><rect width="30" height="142" rx="15" fill="#fff9e8" stroke="#324749" stroke-width="3"/><path d="M21 20v102" stroke="#d0b696" stroke-width="5" stroke-linecap="round"/></g>
<g id="sail"><path d="M0 0L42-75V0" fill="#fff9e8"/><path d="M48-60L75 0H48" fill="#df6445"/><path d="M-6 5h89l-12 12H4Z" fill="#324749"/></g>
<g id="star"><path d="M0-11Q1 0 8 0Q0 1 0 11Q-1 0-8 0Q0-1 0-11" fill="#ffe6a1"/></g>
<style>@keyframes breeze{to{transform:translateX(65px)}}@keyframes float{to{transform:translateY(-5px)}}.clouds{animation:breeze 32s ease-in-out infinite alternate}.boats{animation:float 3s ease-in-out infinite alternate}@media(prefers-reduced-motion:reduce){*{animation:none!important}}.guards{display:flex;gap:8px;margin:12px 0 4px}.guards button{display:flex;flex:1;gap:5px;justify-content:space-between;align-items:center;font-size:14px;padding:8px;min-height:44px}
.guards button:after{content:"";width:32px;height:19px;border-radius:14px;background:radial-gradient(circle at 9px 50%,white 6px,transparent 7px),#976458;flex:none}
.guards button[aria-checked=true]:after{background:radial-gradient(circle at 23px 50%,white 6px,transparent 7px),var(--sea)}
.guards button:disabled:after{opacity:.4}
#guardWarning{font-weight:bold;color:var(--red);margin:6px 0}
</style></defs>
<rect width="1600" height="900" fill="#f5e5c5"/>
<rect x="233" y="-225" width="1134" height="755" rx="147" fill="#fff9e8" stroke="#324749" stroke-width="4"/>
<g clip-path="url(#view)">
<rect width="1600" height="520" fill="#a8d9e6"/>
<circle cx="1008" cy="147" r="68" fill="#ffdc86"/>

<g class="clouds"><use href="#cloud" transform="translate(259 91) scale(1.23)"/><use href="#cloud" transform="translate(1090 66) scale(.85)"/><use href="#cloud" transform="translate(850 184) scale(.74)"/><use href="#cloud" transform="translate(527 220) scale(.6)"/></g>
<path d="M220 311L317 251L346 262L419 220L588 309L875 324L1074 253L1238 282L1370 210V347H220" fill="#93bcc1"/>
<rect y="310" width="1600" height="200" fill="#74bfc9"/>
<path d="M245 311Q330 262 402 295L461 311H245M950 324Q1090 260 1160 264Q1270 198 1380 217V324" fill="#6a9991"/>
<g transform="translate(1150 263)" stroke="#324749" stroke-width="2.5" stroke-linejoin="round"><path d="M-25 5L-15-93H15L25 5" fill="#fff9e8"/><path d="M-20-50h40l3 23h-46" fill="#df6445" stroke="none"/><path d="M-16-95v-23h32v23M-23-93H23" fill="#ffda86"/><path d="M-24-119L0-139L24-119Z" fill="#df6445"/><path d="M0-137v-14M0-77v9M0-9V2" stroke-width="5"/></g>
<path d="M928 328Q998 283 1057 299Q1193 236 1380 288V331" fill="#488375"/>
<g stroke="#fffdf2" stroke-width="3" opacity=".6" stroke-linecap="round"><path d="M250 330h10"/><path d="M443 377h21"/><path d="M636 424h32"/><path d="M829 471h43"/><path d="M1022 363h54"/><path d="M1215 410h10"/><path d="M308 457h21"/><path d="M501 349h32"/><path d="M694 396h43"/><path d="M887 443h54"/><path d="M1080 335h10"/><path d="M1273 382h21"/><path d="M366 429h32"/><path d="M559 476h43"/><path d="M752 368h54"/><path d="M945 415h10"/><path d="M1138 462h21"/><path d="M1331 354h32"/><path d="M424 401h43"/><path d="M617 448h54"/><path d="M810 340h10"/><path d="M1003 387h21"/><path d="M1196 434h32"/><path d="M289 481h43"/><path d="M482 373h54"/><path d="M675 420h10"/><path d="M868 467h21"/><path d="M1061 359h32"/><path d="M1254 406h43"/><path d="M347 453h54"/><path d="M540 345h10"/><path d="M733 392h21"/><path d="M926 439h32"/><path d="M1119 331h43"/><path d="M1312 378h54"/></g>
<g class="boats"><use href="#sail" transform="translate(490 373) scale(.9)"/><use href="#sail" transform="translate(930 399) scale(.54)"/></g>
<use href="#bird" x="580" y="116"/><use href="#bird" transform="translate(635 98) scale(.68)"/><use href="#bird" transform="translate(602 145) scale(.5)"/>
</g>
<rect x="256" y="-210" width="1088" height="715" rx="126" stroke="#324749" stroke-width="4" fill="none"/>
<g stroke="#324749" stroke-width="4" stroke-linejoin="round" stroke-linecap="round">
<path d="M388 0v499M1212 0v499" stroke="#fff9e8" stroke-width="13"/>
<rect x="217" y="495" width="1166" height="24" rx="9" fill="#e6b580"/>
<path d="M0 622H1600V900H0" fill="#e6b580"/>
<path d="M0 651H1600M0 718H1600M0 825H1600M299 622L10 900M571 622L437 900M815 622V900M1089 622L1240 900M1368 622L1588 900" fill="none" stroke="#986e50" opacity=".34" stroke-width="2"/>
<path d="M0 601H1600V626H0" fill="#fff9e8"/>
<ellipse cx="800" cy="763" rx="515" ry="113" fill="#80afa4" stroke="none"/>
<ellipse cx="800" cy="763" rx="480" ry="96" fill="none" stroke="#fff9e8" stroke-width="3" stroke-dasharray="13 10"/>
<g transform="translate(1062 538)"><path d="M19 124v28m215-28v28" stroke-width="10"/><rect x="0" y="14" width="254" height="107" rx="9" fill="#b89575"/>
<use href="#rib" x="0"/><use href="#rib" x="32"/><use href="#rib" x="64"/><use href="#rib" x="96"/><use href="#rib" x="128"/><use href="#rib" x="160"/><use href="#rib" x="192"/><use href="#rib" x="224"/><path d="M254 30h22v100h25" stroke-width="8" fill="none"/><rect x="261" y="7" width="32" height="22" rx="6" fill="#df6445"/></g>
<g transform="translate(1128 441)"><path d="M-33 32l-12 20M33 32l12 20" stroke-width="8"/><path d="M-61-38Q-62-76-23-62L-19-56L-54-28ZM61-38Q62-76 23-62L19-56L54-28Z" fill="#df6445"/><circle r="54" fill="#df6445"/><circle r="43" fill="#fff9e8"/><path transform="rotate(0)" d="M0-34v3" stroke-width="3"/><path transform="rotate(30)" d="M0-34v3" stroke-width="3"/><path transform="rotate(60)" d="M0-34v3" stroke-width="3"/><path transform="rotate(90)" d="M0-34v3" stroke-width="3"/><path transform="rotate(120)" d="M0-34v3" stroke-width="3"/><path transform="rotate(150)" d="M0-34v3" stroke-width="3"/><path transform="rotate(180)" d="M0-34v3" stroke-width="3"/><path transform="rotate(210)" d="M0-34v3" stroke-width="3"/><path transform="rotate(240)" d="M0-34v3" stroke-width="3"/><path transform="rotate(270)" d="M0-34v3" stroke-width="3"/><path transform="rotate(300)" d="M0-34v3" stroke-width="3"/><path transform="rotate(330)" d="M0-34v3" stroke-width="3"/><path d="M-17-10L0 0L14-24" fill="none" stroke-width="5"/></g>
<g transform="translate(0 0)">
<path d="M87 528L56 712H81L120 528M416 528L435 690H461L451 528" fill="#e6b580"/>
<rect x="28" y="502" width="479" height="34" rx="8" fill="#e6b580"/>
<path d="M53 537H477V597H53Z" fill="#fff9e8"/><path d="M224 565h55" stroke-width="8"/>
<path d="M141 492L94 401L187 334" stroke-width="13" fill="none"/><circle cx="94" cy="401" r="13" fill="#df6445"/><rect x="76" y="484" width="132" height="17" rx="8" fill="#df6445"/>
<g transform="translate(189 343) rotate(-26)"><circle cy="23" r="23" fill="#ffe68b"/><path d="M-66 23Q-51-40 0-40Q53-40 66 23Z" fill="#df6445"/><path d="M-11-42v-11h22v11" fill="#324749"/></g>
<rect x="245" y="481" width="148" height="20" rx="6" fill="#fff9e8"/><rect x="257" y="464" width="123" height="17" rx="4" fill="#488375"/>
<g transform="translate(448 395)"><path d="M-39 103L0 0L38 103M0 0v102" fill="none" stroke-width="6"/><g transform="rotate(-21)"><rect x="-52" y="-12" width="109" height="24" rx="5" fill="#e8a450"/><rect x="34" y="-18" width="31" height="36" rx="5" fill="#fff9e8"/><path d="M-64 0h12" stroke-width="11"/></g></g></g>
<g transform="translate(1480 544)"><path d="M-6 30Q-34-88-145-176M0 40Q-4-133 45-261M9 30Q30-56 121-120M-12 31Q-66-72-113-63" fill="none" stroke-width="6"/>
<use href="#leaf" transform="translate(-54 -70) rotate(12)"/><use href="#leaf" transform="translate(-101 -133) rotate(17)"/><use href="#leaf" transform="translate(15 -155) rotate(44)"/><use href="#leaf" transform="translate(34 -212) rotate(87)"/><use href="#leaf" transform="translate(15 -147) scale(-1 1) rotate(13)"/><use href="#leaf" transform="translate(50 -53) scale(-1 1)"/><use href="#leaf" transform="translate(-43 -16) rotate(-22)"/>
<path d="M-93 0H93L66 146Q0 165-66 146Z" fill="#df6445"/><rect x="-103" y="-8" width="206" height="32" rx="9" fill="#ed9568"/><path d="M-72 79Q0 93 72 79" stroke="#fff9e8" stroke-width="9"/></g>
</g>
</svg><button id="pet" aria-label="Remote and expressions" onclick="choose(0);$('panels').scrollIntoView({block:'center'})"><svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 400 400"
     stroke="#203341" stroke-width="4.8" fill="none" stroke-linejoin="round" stroke-linecap="round">
  <title>Aubree · blue fleece</title>
  <defs>
    <g id="track">
      <path fill="#627584" d="M70 158C33 153 19 172 18 244C17 319 30 345 68 344Z"/>
      <path stroke-width="3.4" d="M31 175l24 3M24 194l28 2M20 217l30 1M18 242h32M18 267l31-1M20 291l30-2M24 313l28-3M32 332l24-4"/>
    </g>
  </defs>
  <use href="#track"/>
  <use href="#track" transform="translate(400) scale(-1 1)"/>
  <path fill="#415768" d="M77 165L101 109L305 106L324 163M90 331Q86 369 109 369H289Q312 369 308 333"/>
  <!-- The two rails carry the board. Their lower ends disappear behind the front. -->
  <path fill="#b3e0ef" d="M55 171Q54 145 62 110C65 91 76 80 90 81Q114 80 111 104L103 149M298 149L290 104C286 89 296 79 310 80Q332 79 339 110Q347 144 344 174"/>
  <g stroke-width="3.8">
    <path fill="#516676" d="M122 115V94Q122 90 127 90H149V113M177 112V98H206V109M271 109V91H288V111"/>
    <path fill="#65a298" d="M107 110L291 105L294 122L105 127Z"/>
    <path fill="#b3e0ef" d="M241 105L237 54L263 50L268 107Z"/>
    <g transform="rotate(-8 204 49)">
      <path fill="#425b69" d="M128 36Q122 36 126 43L140 62Q143 66 152 66H264Q271 66 274 59L282 40Q283 36 278 36Z"/>
      <path d="M130 45H278" stroke-width="3"/>
      <circle cx="253" cy="55" r="4.4" fill="#c9eb86" stroke="none"/>
    </g>
    <path d="M191 145Q184 114 155 94Q152 84 162 87C201 105 221 104 251 86" stroke-width="11"/>
    <path d="M191 145Q184 114 155 94Q152 84 162 87C201 105 221 104 251 86" stroke="#ffa751" stroke-width="5.2"/>
  </g>
  <!-- Long edges describe the box. Only the compressed corners break into tufts. -->
  <path fill="#b3e0ef" d="M45 197Q42 181 49 169Q48 152 66 148Q73 134 96 136Q108 128 126 133Q200 129 273 132Q294 128 304 136Q327 135 333 148Q351 151 351 169Q359 182 355 196C359 227 358 273 356 301Q359 320 350 328Q349 347 332 348Q319 362 297 357Q272 362 248 358Q191 361 143 358Q121 362 101 357Q77 362 68 348Q51 347 50 329Q40 319 44 302C41 266 42 224 45 197Z"/>
  <path fill="#101e2a" d="M114 172Q199 170 287 172Q306 172 306 191L305 271Q305 291 287 292Q201 294 112 292Q94 291 94 272L95 191Q95 173 114 172Z"/>
  <path stroke-width="3" d="M75 316q4 8 12 7M317 322q7 0 10-7"/>
<g stroke="#78f7ff" stroke-width="10"><g id="eyes" fill="#78f7ff" stroke="none"><rect x="133" y="203" rx="15" width="30" height="47"/><rect x="237" y="203" rx="15" width="30" height="47"/><path d="M145 212v6m104-6v6" stroke="#fff" stroke-width="7"/></g><path id="lids" d="M130 230q17 18 36 0m66 0q17 18 36 0"/><path d="M187 249q6 12 13 2q7 10 13-2" stroke-width="6"/><path d="M123 253l5 6m7-6l5 6m120-6 5 6m7-6 5 6" stroke-width="5" stroke="#ffaea1"/></g></svg>
</button></div>
<div class="between caption"><div><h1 id="greeting">Hello, Aubree</h1><div id="state">Waiting for the robot</div></div><button class="acc" onclick="pet()">Pet Aubree</button></div>
<div class="stats"><div><small>Room</small><b id="temp">—</b></div><div><small>Humidity</small><b id="hum">—</b></div><div><small>Radiator</small><b id="ndr">—</b></div></div>
<div class="between" id="morning"><b id="nextRing">No alarm data</b><span id="response">Checking heat</span></div></article><aside>
<nav aria-label="Device controls"><button hidden>Robot</button><button>HOME</button><button>ALARM</button><button>INSIGHTS</button><button hidden>Settings</button></nav>
<div id="panels">
<div><section><div class="between"><h2 id="motionMode">Manual</h2><button onclick="post('/api/drive',{action:'mode',mode:S?.proximity?.mode==='stay'?'manual':'stay'})" id="park">Stay</button><span id="motor" class="mut"></span></div>
<label><input type="checkbox" id="ground"> Floor mode · manual 20–1000 mm</label>
<p class="mut">Use on level floors only, away from steps. Switch off before returning to a desk.</p>
<div id="front" role="status">Checking ground sensor</div>
<p id="floorInfo"></p><div class="row"><button id="cal" onclick="floorAction('calibrate')">Calibrate floor</button><button id="unlock" onclick="floorAction('unlock')">Unlock wheels</button></div>
<div class="guards"><button id="edge_guard" role="switch" aria-checked="false" disabled>Anti-fall</button><button id="obstacle_guard" role="switch" aria-checked="false" disabled>Obstacle</button></div>
<p id="guardWarning" role="status"></p>
<div class="pad"><span></span><button id="fwd" disabled aria-label="Forward" data-dir="forward">↑</button><span></span>
<button aria-label="Left" data-dir="left">←</button><button onclick="mv('wiggle')">Wiggle</button><button aria-label="Right" data-dir="right">→</button>
<span></span><button aria-label="Backward" data-dir="backward">↓</button><span></span></div>
<p>Hold an arrow to drive · release to stop. Up to 29 s per hold. One front sensor. Rear and sides are blind.</p>
<output id="driveNote"></output>
<button id="verify" onclick="if(confirm('Only after testing stopping distance and both guards on a clear enclosed floor. Have these checks passed?'))post('/api/floor',{action:'verify_floor',enabled:true})">Confirm floor tests</button>
<div class="row"><button id="walk" data-dir="explore">Explore · 3 steps</button><button id="full">Full screen</button></div>
<p>Explore only under supervision inside a physical barrier. Stay here while Aubree steps, turns and steps again.</p></section>
<section><h2>Expressions</h2><div id="moods"></div><button style="width:100%;margin-top:8px" id="expand" aria-expanded="false">All 20 expressions</button>
<label>Volume <input type="range" id="vol" min="0" max="55" oninput="$('level').textContent=this.value" onchange="setS({volume:+this.value})"><output id="level">—</output></label></section></div>
<div hidden><section><h2>HeaterNode</h2><div class="kv"><span>Link</span><b id="ndl"></b><span>Heat check</span><b id="ndv"></b><span>Peak rise</span><span id="peak"></span><span>Last response</span><span id="http"></span><span>Requests today</span><span id="presses"></span></div>
<p>Only a radiator rise of ≥ 2 °C within 20 minutes confirms warming. A request alone cannot verify the timer.</p>
<label><input type="checkbox" id="heatctl" onchange="toggleHeat(this,'heat_control')">Allow heating control</label>
<button class="acc" id="heat" onclick="pressBot()" disabled>Request one press</button><p id="reason"></p></section>
<section><h2>Morning preheat</h2><label><input type="checkbox" id="autoheat" onchange="toggleHeat(this,'auto_heat')">Preheat before alarm</label>
<div class="row"><label>Target °C<input required type="number" id="tgt" step="0.5" min="10" max="26"></label><label>Lead min<input required type="number" id="lead" min="5" max="180"></label><button onclick="saveTemp()">Save</button></div></section>
<section><h2>Bluetooth Bot</h2><div class="kv"><span>Device</span><span id="ble"></span><span>Last press</span><span id="press"></span></div><button onclick="post('/api/bot/scan')">Scan</button></section></div>
<div hidden><section><h2>Wake up</h2><label><input type="checkbox" id="catch" onchange="setS({catch_me:this.checked})">Catch Me</label><p id="catchHelp"></p><div class="row"><input type="time" id="al" aria-label="Alarm time" oninput="alDirty=true"><label><input type="checkbox" id="alon" onchange="alDirty=true">On</label><button class="acc" onclick="saveAlarm()">Save alarm</button></div>
<p id="alnote"></p><div class="row"><button onclick="post('/api/alarm/snooze',{minutes:5})">Snooze 5 min</button><button onclick="post('/api/alarm/stop')">Stop ringing</button><button onclick="post('/api/alarm/test')">Test ring</button></div></section></div>
<div hidden><section><h2>Morning report</h2><p id="report">No recorded mornings yet</p><h2>Room climate</h2><div class="kv"><span>Comfort</span><span id="comfort"></span><span>Trend</span><span id="trend"></span><span>Room inference</span><span id="hcheck"></span><span>Bond</span><span id="bond"></span></div><p id="envnote"></p><canvas id="chart" width="640" height="140" aria-label="Room temperature history"></canvas><p id="hist"></p></section>
<section><h2>Proximity</h2><div class="kv"><span>Sensor</span><span id="pxs"></span><span>Distance</span><span id="pxd"></span></div>
<label><input type="checkbox" id="pxg" onchange="setS({greet_on:this.checked})">Greet sustained close targets outside quiet hours</label><label><input type="checkbox" id="pxw" onchange="setS({wake_confirm:this.checked})">Sustained close target can stop alarm</label><p>A downward beam checks one spot only. A longer distance may mean an edge, a shorter one an obstacle. No rear or side coverage. Reposition by hand before unlocking.</p></section></div>
<div hidden><section><h2>Room calibration</h2><p id="raw"></p><label>Offset °C <input type="number" min="-5" max="5" step=".1" id="offset" required></label><button onclick="if($('offset').reportValidity())setS({temperature_offset:+$('offset').value})">Apply offset</button>
<h2>Heater mode</h2><div class="row"><button onclick="nodeMode('manual')">Manual</button><button onclick="nodeMode('robot')">Robot</button><button onclick="nodeMode('local')">Local monitoring</button></div><p id="nodeMode"></p><h2>Device</h2><div class="kv" id="sys"></div><a href="/pet">Open pocket companion →</a>
<details><summary>Motor calibration</summary><label><input type="checkbox" id="inva" onchange="setS({invert_a:this.checked})">Reverse motor A</label><label><input type="checkbox" id="invb" onchange="setS({invert_b:this.checked})">Reverse motor B</label></details></section><section><h2>Recent events</h2><div id="log"></div></section></div>
</div></aside></main><div id="toast" role="status"></div>
<script>
const $=id=>document.getElementById(id),all=q=>Array.from(document.querySelectorAll(q)),num=Number.isFinite
const txt=(id,v)=>$(id).textContent=v??'—',deg=v=>num(v)?v.toFixed(1)+'°C':'—'
let S=null,busy=false,reading=false,tab=0,alDirty=false,tempDirty=false,last=0,timer,aux=false,auxAt=0,moveAt=0
let hold=0,previous='',seen=false,queued=false
try{[hold,previous,seen,queued]=JSON.parse(localStorage.getItem('aubreeHeatV1')||'[0,"",false,false]')}catch{}
function persist(){try{localStorage.setItem('aubreeHeatV1',JSON.stringify([hold,previous,seen,queued]))}catch{}}
function toast(t){txt('toast',t);clearTimeout(timer);timer=setTimeout(()=>txt('toast',''),4800)}
const tabs=all('nav button'),panels=all('#panels>div')
function choose(i){finish();
 if(i===3&&live())request('/api/wakelog').then(({mornings})=>{
  txt('report',mornings.map(m=>[m.ring,m.end_method,num(m.response_s)?m.response_s+' s':'',m.snoozes+' snoozes',m.preheat_result].filter(Boolean).join(' · ')).join('\n')||'No recorded mornings yet')
 }).catch(()=>txt('report','Report unavailable'));tab=i;tabs.forEach((b,k)=>{b.setAttribute('aria-pressed',i===k);panels[k].hidden=i!==k});auxAt=0;more()}
tabs.forEach((b,i)=>b.onclick=()=>choose(i))
const moods='gentle happy excited shy curious content sleepy sleeping surprised cold thinking heating target_ok wifi_ok angry sad waking mischievous annoyed bashful'.split(' ')
moods.forEach((m,i)=>{const b=document.createElement('button');b.textContent=m.replace('_',' ');b.hidden=i>=6;b.onclick=()=>post('/api/expression',{expression:m});$('moods').appendChild(b)})
$('expand').onclick=()=>{const open=$('expand').getAttribute('aria-expanded')!='true';$('expand').setAttribute('aria-expanded',open);all('#moods button').slice(6).forEach(b=>b.hidden=!open);txt('expand',open?'Show fewer':'All 20 expressions')}
;['lead','tgt'].forEach(id=>$(id).oninput=()=>tempDirty=true)
function live(){return S&&Date.now()-last<8500}
function linked(){const n=S?.node;return live()&&n?.configured===true&&n.reachable===true&&num(n.age_s)&&n.age_s>=0&&n.age_s+(Date.now()-last)/1000<=20}
function valid(){return linked()&&S.node.radiator_valid===true&&num(S.node.radiator_c)}
function block(){
 if(!live())return 'Waiting for a fresh robot reading'
 const h=S.heating,n=S.node
 if(!linked())return 'Check the HeaterNode connection'
 if(!valid())return 'No valid radiator sample'
 if(hold>Date.now())return 'Observation lock · '+Math.ceil((hold-Date.now())/60000)+' min'
 if(h?.control_enabled!==true)return 'Heating control is off'
 if(n.press_pending)return 'Request pending'
 if(h.cooldown_s>0)return 'Cooldown · '+Math.ceil(h.cooldown_s/60)+' min'
 if(![0,1,2].includes(h.presses_today)||h.presses_today>=h.max_per_day)return 'Check daily limit'
 if(![0,202].includes(n.last_press_http))return 'Inspect previous request on device'
 if(n.press_allowed!==true||h.press_allowed_now!==true||h.cooldown_s!==0||!['none','confirmed','no_rise','no_data'].includes(n.verdict))return h.press_blocked_reason||'Busy or locked'
 return ''
}
function lock(){
 if(drive&&(!live()||!S.proximity?.motion_allowed)){finish();return}
 all('button:not(#signin button):not(nav button):not(.stop):not(#expand):not(#retry),input:not(#pw)').forEach(b=>b.disabled=!!busy||!live())
 const p=S?.proximity
 all('.pad button').forEach(el=>el.disabled=!!busy||!live()||p?.motion_allowed!==true)
 for(const id of ['edge_guard','obstacle_guard']){
  $(id).disabled=!!busy||!live()||typeof p?.[id]!=='boolean'
  $(id).setAttribute('aria-checked',String(p?.[id]===true))
 }
 $('catch').disabled=!!busy||!live()||S.alarm?.ringing||S.alarm?.snoozed
 $('cal').hidden=!!p?.motion_allowed||!!p?.floor_mode
 $('unlock').hidden=!p?.can_unlock||p?.motion_allowed||!!p?.floor_mode
 $('walk').disabled=!p?.autonomous_ready||!!busy||!live()||p?.motion_allowed!==true||!protectedDrive(p)
 if(!protectedDrive(p)||!p?.autonomous_ready)document.querySelector('.pad button:not([data-dir])').disabled=true
 if(!$('ground').checked)document.querySelector('[data-dir=backward]').disabled=true
 $('cal').disabled=!!busy||!live()||!p?.fresh||p?.calibrating||S.motor!=='idle'
 $('unlock').disabled=!!busy||!live()||!p?.can_unlock
 const reason=block();$('heat').disabled=!!busy||!!reason;txt('reason',reason||'Ready for one supervised request')
}
async function request(url,data){
 const ctrl=new AbortController(),t=setTimeout(()=>ctrl.abort(),url==='/api/drive'?340:5000)
 try{
 const r=await fetch(url,{signal:ctrl.signal,cache:'no-store',redirect:'error',headers:headers(),keepalive:data?.action==='release',...(data?{method:'POST',body:JSON.stringify(data)}:{})})
 if(r.status===401){
   txt('feedback',auth?'Password rejected. Please try again.':'Sign in to control your robot.')
   auth='';$('signin').hidden=false;offline('Sign in required');throw Error('Login required')
 }
 if(r.status===403)throw Error('Control disabled · check WEB_PASSWORD')
 const j=await r.json()
 if(!r.ok||data&&j.success!==true)throw Error(j.message||'HTTP '+r.status)
 if(url==='/api/bot/press'&&r.status!==202)throw Error('Unexpected response')
 return j
 }finally{clearTimeout(t)}
}
async function post(url,data={}){finish();
 if(busy||!live())return false
 busy=true;lock()
 try{const j=await request(url,data)
 if(url==='/api/bot/press'){queued=true;persist();toast('Robot queued the request · heat unverified')}
 else toast(j.message||'Accepted')
 return true
 }catch(e){toast(e.message+' · No retry. Check the device.');return false}
 finally{busy=false;lock();refresh()}
}
async function stopNow(){finish();try{await request('/api/stop',{});toast('Robot acknowledged STOP')}catch(e){toast('STOP unconfirmed · check robot immediately')}refresh()}
function nodeMode(mode){post('/api/node/mode',{mode})}
function pet(){post('/api/pet')}
function protectedDrive(p){return p?.edge_guard===true&&p.obstacle_guard===true}
for(const action of ['edge_guard','obstacle_guard']){
 $(action).onclick=()=>{
  finish()
  if(!live()||typeof S.proximity?.[action]!=='boolean')return
  const enabled=!S.proximity[action]
  if(!enabled&&!confirm('Turn off '+$(action).textContent+' protection until you restore it or restart Aubree? Use only on clear level ground, away from stairs and edges. Manual driving only.'))return
  post('/api/floor',{action,enabled,confirm_ground:!enabled})
 }
}
function floorAction(action){
 if(confirm(action==='calibrate'?'Place Aubree on a wide, flat surface, well away from edges. Keep still. Replace this session’s floor reference?':'Check that all wheels are supported and the path is clear. Unlock wheels under the current protection settings?'))post('/api/floor',{action})
}
function mv(direction){if(Date.now()-moveAt<900)return;moveAt=Date.now();post('/api/motor',{direction,duration_ms:300})}
function setS(o){return post('/api/settings',o)}
function toggleHeat(el,key){const v=el.checked;el.checked=!v;if(confirm((v?'Enable ':'Disable ')+(key==='heat_control'?'heating control':'automatic preheat')+' on the robot? This setting persists.'))setS({[key]:v})}
async function saveTemp(){if(!$('tgt').reportValidity()||!$('lead').reportValidity())return;if(await setS({target_temperature:+$('tgt').value,preheat_minutes:+$('lead').value}))tempDirty=false}
async function saveAlarm(){const on=$('alon').checked;if(on&&!$('al').value)return toast('Pick a time first');const [hour,minute]=$('al').value.split(':').map(Number);if(await post(on?'/api/alarm':'/api/alarm/cancel',on?{hour,minute}:{}))alDirty=false}
function pressBot(){
 if(busy||block()||!confirm('Check the physical timer first. One press can change the timer setting. Confirm one press?'))return
 if(block()){refresh();return toast('Readings expired. Check again.')}
 hold=Date.now()+1200000;previous=S.node.verdict;seen=false;queued=false;persist()
 post('/api/bot/press',{source:S.node.state==='REHEAT_NEEDED'?'reheat-confirm':'dashboard'})
}
function radar(){
 const n=S?.node||{},ok=linked(),good=valid(),pending=Date.now()<hold&&!seen
 txt('ndl',!live()?'Unknown':ok?'Online · '+n.age_s+' s at poll':n.configured?n.detail||'No fresh report':'Not configured')
 txt('ndr',good?deg(n.radiator_c):'—')
 txt('peak',good&&!pending&&n.verdict!=='none'?deg(n.max_rise_c):'—')
 txt('http',ok&&n.last_press_http>0?'HTTP '+n.last_press_http:'—')
 txt('ndv',!ok?'Unknown':!good?'Sensor unavailable':n.last_press_http===409?'Request denied':n.last_press_http===-1?'Outcome unknown':pending?(queued?'Queued · unverified':'Awaiting evidence'):({watching:'Watching for a rise',confirmed:num(n.max_rise_c)&&n.max_rise_c>=2?'Rise confirmed':'Evidence incomplete',no_rise:'No rise confirmed',no_data:'No data',none:'No active check'})[n.verdict]||'Unknown')
}
function render(){
 const s=S||{},e=s.environment||{},n=s.node||{},h=s.heating||{},p=s.proximity||{},a=s.alarm||{},i=s.insight||{},b=s.bot||{}
 const validRoom=e.valid===true&&num(e.age_s)&&e.age_s>=0&&e.age_s+(Date.now()-last)/1000<=120&&num(e.temperature)&&num(e.humidity)
 txt('link',S?'Online':'Offline');$('link').className=S?'up':''
 txt('state',S?[s.state,s.expression,location.hostname||s.wifi?.ip].filter(Boolean).join(' · '):'No current reading')
 txt('greeting',a.ringing?'Wake up!':s.state==='SLEEPING'?'Quiet time':'Hello, Aubree')
 $('pet').classList.toggle('sleep',s.state==='SLEEPING'||s.expression==='sleeping')
 txt('temp',validRoom?deg(e.temperature):'—');txt('hum',validRoom?Math.round(e.humidity)+'%':'—')
 $('ground').checked=!!p.floor_mode
 $('verify').hidden=!p.floor_mode||p.autonomous_ready
 txt('park',p.mode==='stay'?'Manual':'Stay')
 txt('motionMode',p.mode==='stay'?'Stay':p.mode==='explore'?'Explore':'Manual')
 $('catch').checked=!!a.catch_me
 txt('catchHelp',a.catch_me?'Hold the pad 2 seconds to finish. Tap for 5 minutes, twice. '+(p.autonomous_ready?'Floor movement enabled.':'Stationary ringing.'):'Gentle · sound only')
 txt('raw',e.valid?'Raw '+e.raw_c+' °C · Offset '+e.temperature_offset+' °C'+(e.calibrated?'':' · Uncalibrated'):'No fresh reading')
 txt('nodeMode',n.reachable?[n.mode,n.state,n.trend].join(' · '):'Offline')
 txt('nextRing',a.ringing?'Ringing':a.snoozed?'Snoozed':a.enabled?'Wake '+(a.next||'· clock pending'):'No alarm set')
 txt('response',n.reachable&&n.radiator_valid?n.state||n.verdict:'Heat unknown')
 const ready=p.motion_allowed===true,ap=s.hotspot
 txt('front',!S?'Wheels locked · offline':(ready?'Wheels unlocked':p.motion_reason||'Wheels locked')+(p.fresh&&num(p.distance_mm)?' · '+p.distance_mm+' mm':''))
 txt('floorInfo',p.floor_mode?'Manual · flat floor only, away from steps. No desk edge protection.':num(p.floor_mm)?'Reference '+p.floor_mm+' mm'+(p.last_hazard?' · Last: '+p.last_hazard:''):'Keep still while the sensor checks the surface.')
 if(num(p.min_mm)&&num(p.max_mm)){
  const limits=[]
  if(p.floor_mode||p.obstacle_guard)limits.push('below '+p.min_mm+' mm')
  if(p.floor_mode||p.edge_guard)limits.push('above '+p.max_mm+' mm')
  if(limits.length)$('floorInfo').textContent+=' · Stop '+limits.join(' or ')
 }
 const off=[p.edge_guard===false?'Anti-fall':'',p.obstacle_guard===false?'Obstacle':''].filter(Boolean)
 txt('guardWarning',off.length?off.join(' + ')+' off · Manual only. Keep on level ground.':protectedDrive(p)?'':'Protection status unavailable')
 $('front').style.color=ready?'var(--sea)':'var(--red)'
 txt('motor',s.motor);txt('envnote',validRoom?'SHT3X · '+e.age_s+' s old at poll':e.error||'No current room reading')
 txt('comfort',validRoom?[i.comfort,i.humidity_class,i.comfort_score>=0?i.comfort_score+'/100':''].filter(Boolean).join(' · ')||'—':'—')
 txt('trend',validRoom&&num(i.trend_c_per_hour)?i.trend_c_per_hour.toFixed(2)+' °C/h':'—')
 const hc=i.heater_check
 txt('hcheck',validRoom&&hc?hc.verdict+(num(hc.rise_c)&&hc.verdict!=='none'?' · '+deg(hc.rise_c)+' in '+Math.round(hc.elapsed_s/60)+' min':'')+(hc.timer_ended?' · cooling':''):'—')
 txt('bond',num(i.bond)?i.bond+'/100':'—')
 if(hold>Date.now()&&!seen&&linked()&&n.last_press_http===202&&n.verdict!==previous&&['watching','confirmed','no_rise','no_data'].includes(n.verdict)&&n.age_s<=(Date.now()-hold+1200000)/1000){seen=true;persist()}
 radar()
 txt('pxs',!S?'—':p.available?p.fresh?'Ready':'Stale':'Unavailable');txt('pxd',p.available&&p.fresh&&num(p.distance_mm)?p.distance_mm+' mm'+(p.present?' · present':''):'—')
 txt('presses',num(h.presses_today)?h.presses_today+' / '+h.max_per_day:'—')
 txt('ble',[b.mac,b.activity].filter(Boolean).join(' · ')||'—');txt('press',[b.press_state,b.detail].filter(Boolean).join(' · ')||'—')
 txt('alnote',S?[(a.ringing?'Ringing':a.snoozed?'Snoozed':a.enabled?'On':'Off'),a.next,a.preheat_note].filter(Boolean).join(' · '):'—')
 if(!alDirty){$('al').value=num(a.hour)?[a.hour,a.minute].map(v=>String(v).padStart(2,'0')).join(':'):'';$('alon').checked=!!a.enabled}
 if(!tempDirty){$('tgt').value=h.target_temperature??'';$('lead').value=h.preheat_minutes??''}
 for(const [id,val] of Object.entries({pxg:p.greet_on,pxw:p.wake_confirm,heatctl:h.control_enabled,autoheat:h.auto_preheat,inva:s.motor_invert?.a,invb:s.motor_invert?.b}))$(id).checked=!!val
 if(document.activeElement!==$('vol')||!S){$('vol').value=s.audio?.volume??0;txt('level',s.audio?.volume)}
 all('#moods button').forEach((el,k)=>el.classList.toggle('current',moods[k]===s.expression))
 txt('sys','')
 for(const [key,v] of Object.entries({'Firmware':s.firmware,Hotspot:ap?.ready?ap.ssid+' · '+ap.ip:'Unavailable','Upstream IP':s.wifi?.connected?s.wifi.ip:'Offline','Wi-Fi':s.wifi?.connected&&num(s.wifi?.rssi)?s.wifi.rssi+' dBm':null,Clock:s.time_valid?s.local_time:S?'Not synced':null,Voice:s.voice?.phase,Backend:s.voice?.backend_reachable==null?null:s.voice.backend_reachable?'Online':'Unavailable',Motor:s.motor,Uptime:num(s.uptime_s)?s.uptime_s+' s':null,Heap:s.free_heap,Reset:s.reset_reason,'Audio underruns':s.audio?.underruns})){
 for(const x of [key,v]){const el=document.createElement('span');el.textContent=x??'—';$('sys').appendChild(el)}
 }
 lock()
}
function offline(msg){finish();$('ground').checked=false;S=null;render();txt('notice',msg);const retry=document.createElement('button');retry.id='retry';retry.textContent='Reconnect';retry.onclick=()=>location.reload();$('notice').appendChild(retry)}
async function refresh(){
 if(reading||busy||document.hidden||!$('signin').hidden)return
 reading=true
 try{const s=await request('/api/status')
 if(!s.environment||!s.heating||!s.state)throw Error('Invalid status')
 S=s;last=Date.now();txt('notice','');render()
 }catch(e){offline('Status unavailable · '+e.message)}
 finally{reading=false}
 more()
}
async function more(){
 if(!live()||aux||busy||tab<3||Date.now()-auxAt<15000)return
 const t=tab;aux=true;auxAt=Date.now()
 try{if(t===4){const ev=await request('/api/events');txt('log',ev.map(x=>x.t+'s ['+x.tag+'] '+x.msg).reverse().join('\n')||'No events yet')}
 else{const h=await request('/api/history');draw(h.points.filter(p=>num(p.t)));txt('hist','One sample per minute')}}
 catch{txt(t===4?'log':'hist','History unavailable');if(t===3)draw([])}
 finally{aux=false}
}
function draw(h){const c=$('chart'),x=c.getContext('2d');x.clearRect(0,0,c.width,c.height);if(!h.length){x.fillStyle='#526863';x.fillText('history fills in once per minute',10,20);return}
const t=h.map(p=>p.t),mn=Math.min(...t)-0.5,mx=Math.max(...t)+0.5,W=c.width,H=c.height;x.strokeStyle='#d9d8c8';for(let i=0;i<4;i++){x.beginPath();x.moveTo(0,i*H/4);x.lineTo(W,i*H/4);x.stroke()}
x.strokeStyle='#c15e38';x.lineWidth=3;x.beginPath();h.forEach((p,i)=>{const X=h.length<2?W/2:i*W/(h.length-1),Y=H-(p.t-mn)/(mx-mn)*H;i?x.lineTo(X,Y):x.moveTo(X,Y)});x.stroke();
x.fillStyle='#526863';x.font='20px sans-serif';x.fillText(mx.toFixed(1)+'°',4,20);x.fillText(mn.toFixed(1)+'°',4,H-6)}

let auth='',drive=null
function headers(){
 return {'X-Aubree':'app','Content-Type':'application/json',...(auth?{Authorization:auth}:{})}
}
$('signin').onsubmit=e=>{
 e.preventDefault()
 auth='Basic '+btoa(String.fromCharCode(...new TextEncoder().encode('companion:'+$('pw').value)))
 $('pw').value=''
 $('signin').hidden=true
 refresh()
}
function release(ticket){
 if(ticket)request('/api/drive',{action:'release',ticket}).catch(()=>toast('Release not confirmed · check wheels'))
}
function finish(){
 const d=drive
 if(!d)return
 drive=null;clearTimeout(d.timer);release(d.ticket)
 d.el.classList.remove('held')
 txt('walk','Explore · 3 steps')
 txt('driveNote','')
 lock()
}
async function beginDrive(el,pointer){
 let direction=el.dataset.dir
 if(drive||busy||!live()||el.disabled||S.proximity?.motion_allowed!==true)return
 const walk=direction==='explore'
 if(walk&&!confirm('Stay beside Aubree on a flat surface with physical barriers on all sides. Three short movements. The first begins almost immediately. Keep this page open. Start?'))return
 if(!live())return
 const d=drive={el,pointer,seq:0,start:performance.now()}
 el.classList.add('held')
 if(walk)txt('walk','Cancel exploration')
 txt('driveNote','Checking wheels…')
 async function beat(){
   if(drive!==d)return
   const elapsed=performance.now()-d.start
   if(document.hidden||!live()||elapsed>=(walk?26000:29000)){finish();return}
   try{
    const r=await request('/api/drive',{action:'pulse',direction:d.direction||direction,ticket:d.ticket,seq:++d.seq})
    if(drive!==d)return
    txt('driveNote',walk?('Exploring · '+r.message):direction+' · release to stop')
    d.timer=setTimeout(beat,105)
   }catch(e){if(drive===d){finish();toast(e.message);refresh()}}
 }
 try{
  const r=await request('/api/drive',{action:'prepare',direction,ground:$('ground').checked})
  if(!r.ticket)throw Error('Drive unavailable')
  if(drive!==d)return release(r.ticket)
  d.ticket=r.ticket
  beat()
 }catch(e){if(drive===d){finish();toast(e.message)}}
}
$('ground').onchange=e=>{
 finish()
 // Changing surfaces cancels the old session. A new press is required.
 post('/api/floor',{action:'floor_mode',enabled:e.target.checked})
 lock()
}
$('walk').onclick=()=>drive?finish():beginDrive($('walk'),null)
for(const el of all('.pad [data-dir]')){
 el.oncontextmenu=e=>e.preventDefault()
 el.onpointerdown=e=>{
  if(!e.isPrimary||e.button!==0||drive)return
  e.preventDefault();el.setPointerCapture(e.pointerId);beginDrive(el,e.pointerId)
 }
 el.onpointermove=e=>{
  if(drive?.pointer!==e.pointerId)return
  const target=document.elementFromPoint(e.clientX,e.clientY)?.closest('.pad [data-dir]')
  if(target&&!target.disabled)drive.direction=target.dataset.dir
  else finish()
 }
 el.onlostpointercapture=el.onpointercancel=el.onpointerup=e=>{if(drive?.pointer===e.pointerId)finish()}
 el.onkeydown=e=>{if([' ','Enter'].includes(e.key)){e.preventDefault();if(!e.repeat)beginDrive(el,'key')}}
 el.onkeyup=e=>{if(drive?.pointer==='key'&&[' ','Enter'].includes(e.key))finish()}
 el.onblur=()=>{if(drive?.pointer==='key')finish()}
}
for(const ev of ['pagehide','blur','offline'])window.addEventListener(ev,finish)
document.addEventListener('visibilitychange',()=>{if(document.hidden){finish();$('ground').checked=false;lock()}})
$('full').onclick=async()=>{
 try{if(document.fullscreenElement)await document.exitFullscreen();else await document.documentElement.requestFullscreen()}
 catch{toast('Use Share → Add to Home Screen → Open as Web App if available')}
}

choose(1);lock();refresh();setInterval(refresh,3000)
setInterval(()=>{if(S&&!live())offline('Status expired');else if(S){radar();lock()}},1000)
document.addEventListener('visibilitychange',()=>{if(!document.hidden){if(!live())offline('Refreshing status');refresh()}})


</script></body></html>)HTML";
