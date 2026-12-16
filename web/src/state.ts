export const scenarios=['normal','accepted','watching','confirmed','no_rise','offline','cooldown','busy','denied','sensor error','alarm','sleeping','listening','speaking','cold']
export function sample(k:string){
 const check=['watching','confirmed','no_rise'].includes(k)
 const rise=k==='confirmed'?2.4:k==='watching'?1.1:0.4
 const locked=check||['accepted','cooldown','busy','denied'].includes(k)
 return {online:k!=='offline',updated_at:new Date().toISOString(),heating_available:true,status:{
 state:k,expression:'idle',environment:{valid:k!=='sensor error',age_s:2,temperature:k==='cold'?16.7:20.8,humidity:48},
 node:{configured:true,reachable:k!=='offline',radiator_valid:k!=='sensor error',age_s:2,radiator_c:check?21+rise:21,baseline:check?21:null,elapsed:check?(k==='no_rise'?20:k==='confirmed'?14:7):null,max_rise_c:check?rise:null,verdict:check?k:'none',last_press_http:k==='denied'?409:k==='accepted'||check?202:0,press_allowed:!locked},
 heating:{auto_preheat:false,control_enabled:true,presses_today:locked?1:0,cooldown_s:k==='cooldown'?480:k==='watching'?180:k==='accepted'?600:0,press_allowed_now:!locked},alarm:{enabled:true,ringing:k==='alarm',hour:7,minute:30}}}
}
export type Snapshot=ReturnType<typeof sample>
export function read(s:Snapshot,now=Date.now()){
 const {node:n,environment:e,heating:h}=s.status
 const dt=(now-Date.parse(s.updated_at))/1000
 const online=s.online===true&&dt>=0&&dt<=45
 const room=online&&e?.valid===true&&Number.isFinite(e.age_s)&&e.age_s>=0&&e.age_s+dt<=120&&Number.isFinite(e.temperature)&&Number.isFinite(e.humidity)&&e.humidity>=0&&e.humidity<=100
 const linked=online&&n?.configured===true&&n.reachable===true&&Number.isFinite(n.age_s)&&n.age_s>=0&&n.age_s+dt<=20
 const valid=linked&&n.radiator_valid===true&&Number.isFinite(n.radiator_c)
 const result=!linked?'Node unknown':!valid||n.verdict==='no_data'?'Sensor unavailable':n.verdict==='unknown'?'Outcome unknown':n.verdict==='queued'?'Robot queued · unverified':n.last_press_http===409?'Request denied':n.last_press_http===-1?'Outcome unknown':n.verdict==='confirmed'?(Number.isFinite(n.max_rise_c)&&Number(n.max_rise_c)>=2?'Rise confirmed':'Evidence incomplete'):n.verdict==='watching'?'Watching for a rise':n.verdict==='no_rise'?'No rise confirmed':n.last_press_http===202?'Accepted · unverified':n.verdict==='none'?'No active check':'Unknown'
 const reason=!valid?result:!s.heating_available?'Supervised control disabled':h?.control_enabled===false?'Robot heat control is off':h?.auto_preheat!==false?'Check preheat settings':n.last_press_http===409?'Request denied':n.last_press_http===-1?'Check the device':h.presses_today>=3?'Daily limit reached':h.cooldown_s>0?'Cooldown · '+Math.ceil(h.cooldown_s/60)+' min':n.press_allowed!==true||h.press_allowed_now!==true||h.control_enabled!==true||h.cooldown_s!==0||![0,1,2].includes(h.presses_today)||!['none','confirmed','no_rise'].includes(n.verdict)?'Busy or locked':''
 return {online,room,valid,linked,result,reason,can:!reason}
}
