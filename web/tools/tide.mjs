import {writeFileSync} from 'node:fs'
const repeat=(n,fn)=>Array.from({length:n},(_,i)=>fn(i)).join('')
for(const night of [false,true]){
const [wall,sky,water,hill,far,wood,rug,cloud,ink,paper,green]=night?
['#61717e','#203750','#385771','#365666','#47617c','#aa785e','#637d7d','#425976','#253847','#ffe7bb','#518581']:
['#f5e5c5','#a8d9e6','#74bfc9','#6a9991','#93bcc1','#e6b580','#80afa4','#fffdf2','#324749','#fff9e8','#488375']
const red='#df6445'
const picture=`<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1600 900">
<defs>
<clipPath id="view"><rect x="256" y="-210" width="1088" height="715" rx="126"/></clipPath>
<path id="cloud" d="M0 52q8-25 43-22q19-51 75-17q40-9 57 24q47-6 62 15Z" fill="${cloud}"/>
<path id="bird" d="M0 0q12-4 20 9q5-15 19-15" fill="none" stroke="${ink}" stroke-linecap="round" stroke-width="3"/>
<g id="leaf"><path d="M0 0Q-45-85-120-55Q-99 28 0 0" fill="${green}"/><path d="M0 0L-88-41" fill="none" stroke="#285c54" stroke-width="3"/></g>
<g id="rib"><rect width="30" height="142" rx="15" fill="${paper}" stroke="${ink}" stroke-width="3"/><path d="M21 20v102" stroke="#d0b696" stroke-width="5" stroke-linecap="round"/></g>
<g id="sail"><path d="M0 0L42-75V0" fill="${paper}"/><path d="M48-60L75 0H48" fill="${red}"/><path d="M-6 5h89l-12 12H4Z" fill="${ink}"/></g>
<g id="star"><path d="M0-11Q1 0 8 0Q0 1 0 11Q-1 0-8 0Q0-1 0-11" fill="#ffe6a1"/></g>
<style>@keyframes breeze{to{transform:translateX(65px)}}@keyframes float{to{transform:translateY(-5px)}}.clouds{animation:breeze 32s ease-in-out infinite alternate}.boats{animation:float 3s ease-in-out infinite alternate}@media(prefers-reduced-motion:reduce){*{animation:none!important}}</style></defs>
<rect width="1600" height="900" fill="${wall}"/>
<rect x="233" y="-225" width="1134" height="755" rx="147" fill="${paper}" stroke="${ink}" stroke-width="4"/>
<g clip-path="url(#view)">
<rect width="1600" height="520" fill="${sky}"/>
<circle cx="1008" cy="147" r="68" fill="${night?'#fff0b9':'#ffdc86'}"/>
${night?'<circle cx="1033" cy="126" r="61" fill="#203750"/>'+repeat(48,i=>`<use href="#star" transform="translate(${280+i*179%1020} ${13+i*127%275}) scale(${i%4===0?1:.35})"/>`):''}
<g class="clouds"><use href="#cloud" transform="translate(259 91) scale(1.23)"/><use href="#cloud" transform="translate(1090 66) scale(.85)"/><use href="#cloud" transform="translate(850 184) scale(.74)"/><use href="#cloud" transform="translate(527 220) scale(.6)"/></g>
<path d="M220 311L317 251L346 262L419 220L588 309L875 324L1074 253L1238 282L1370 210V347H220" fill="${far}"/>
<rect y="310" width="1600" height="200" fill="${water}"/>
<path d="M245 311Q330 262 402 295L461 311H245M950 324Q1090 260 1160 264Q1270 198 1380 217V324" fill="${hill}"/>
<g transform="translate(1150 263)" stroke="${ink}" stroke-width="2.5" stroke-linejoin="round"><path d="M-25 5L-15-93H15L25 5" fill="${paper}"/><path d="M-20-50h40l3 23h-46" fill="${red}" stroke="none"/><path d="M-16-95v-23h32v23M-23-93H23" fill="#ffda86"/><path d="M-24-119L0-139L24-119Z" fill="${red}"/><path d="M0-137v-14M0-77v9M0-9V2" stroke-width="5"/></g>
<path d="M928 328Q998 283 1057 299Q1193 236 1380 288V331" fill="${green}"/>
<g stroke="${cloud}" stroke-width="3" opacity=".6" stroke-linecap="round">${repeat(35,i=>`<path d="M${250+i*193%1100} ${330+i*47%155}h${10+i%5*11}"/>`)}</g>
<g class="boats"><use href="#sail" transform="translate(490 373) scale(.9)"/><use href="#sail" transform="translate(930 399) scale(.54)"/></g>
<use href="#bird" x="580" y="116"/><use href="#bird" transform="translate(635 98) scale(.68)"/><use href="#bird" transform="translate(602 145) scale(.5)"/>
</g>
<rect x="256" y="-210" width="1088" height="715" rx="126" stroke="${ink}" stroke-width="4" fill="none"/>
<g stroke="${ink}" stroke-width="4" stroke-linejoin="round" stroke-linecap="round">
<path d="M388 0v499M1212 0v499" stroke="${paper}" stroke-width="13"/>
<rect x="217" y="495" width="1166" height="24" rx="9" fill="${wood}"/>
<path d="M0 622H1600V900H0" fill="${wood}"/>
<path d="M0 651H1600M0 718H1600M0 825H1600M299 622L10 900M571 622L437 900M815 622V900M1089 622L1240 900M1368 622L1588 900" fill="none" stroke="#986e50" opacity=".34" stroke-width="2"/>
<path d="M0 601H1600V626H0" fill="${paper}"/>
<ellipse cx="800" cy="763" rx="515" ry="113" fill="${rug}" stroke="none"/>
<ellipse cx="800" cy="763" rx="480" ry="96" fill="none" stroke="${paper}" stroke-width="3" stroke-dasharray="13 10"/>
<g transform="translate(1062 538)"><path d="M19 124v28m215-28v28" stroke-width="10"/><rect x="0" y="14" width="254" height="107" rx="9" fill="#b89575"/>
${repeat(8,i=>`<use href="#rib" x="${i*32}"/>`)}<path d="M254 30h22v100h25" stroke-width="8" fill="none"/><rect x="261" y="7" width="32" height="22" rx="6" fill="${red}"/></g>
<g transform="translate(1128 441)"><path d="M-33 32l-12 20M33 32l12 20" stroke-width="8"/><path d="M-61-38Q-62-76-23-62L-19-56L-54-28ZM61-38Q62-76 23-62L19-56L54-28Z" fill="${red}"/><circle r="54" fill="${red}"/><circle r="43" fill="${paper}"/>${repeat(12,i=>`<path transform="rotate(${30*i})" d="M0-34v3" stroke-width="3"/>`)}<path d="M-17-10L0 0L14-24" fill="none" stroke-width="5"/></g>
<g transform="translate(0 0)">
<path d="M87 528L56 712H81L120 528M416 528L435 690H461L451 528" fill="${wood}"/>
<rect x="28" y="502" width="479" height="34" rx="8" fill="${wood}"/>
<path d="M53 537H477V597H53Z" fill="${paper}"/><path d="M224 565h55" stroke-width="8"/>
<path d="M141 492L94 401L187 334" stroke-width="13" fill="none"/><circle cx="94" cy="401" r="13" fill="${red}"/><rect x="76" y="484" width="132" height="17" rx="8" fill="${red}"/>
<g transform="translate(189 343) rotate(-26)"><circle cy="23" r="23" fill="#ffe68b"/><path d="M-66 23Q-51-40 0-40Q53-40 66 23Z" fill="${red}"/><path d="M-11-42v-11h22v11" fill="${ink}"/></g>
<rect x="245" y="481" width="148" height="20" rx="6" fill="${paper}"/><rect x="257" y="464" width="123" height="17" rx="4" fill="${green}"/>
<g transform="translate(448 395)"><path d="M-39 103L0 0L38 103M0 0v102" fill="none" stroke-width="6"/><g transform="rotate(-21)"><rect x="-52" y="-12" width="109" height="24" rx="5" fill="#e8a450"/><rect x="34" y="-18" width="31" height="36" rx="5" fill="${paper}"/><path d="M-64 0h12" stroke-width="11"/></g></g></g>
<g transform="translate(1480 544)"><path d="M-6 30Q-34-88-145-176M0 40Q-4-133 45-261M9 30Q30-56 121-120M-12 31Q-66-72-113-63" fill="none" stroke-width="6"/>
<use href="#leaf" transform="translate(-54 -70) rotate(12)"/><use href="#leaf" transform="translate(-101 -133) rotate(17)"/><use href="#leaf" transform="translate(15 -155) rotate(44)"/><use href="#leaf" transform="translate(34 -212) rotate(87)"/><use href="#leaf" transform="translate(15 -147) scale(-1 1) rotate(13)"/><use href="#leaf" transform="translate(50 -53) scale(-1 1)"/><use href="#leaf" transform="translate(-43 -16) rotate(-22)"/>
<path d="M-93 0H93L66 146Q0 165-66 146Z" fill="${red}"/><rect x="-103" y="-8" width="206" height="32" rx="9" fill="#ed9568"/><path d="M-72 79Q0 93 72 79" stroke="${paper}" stroke-width="9"/></g>
</g>
</svg>`
await writeFileSync('public/tide-'+(night?'night':'day')+'.svg',picture)
}
