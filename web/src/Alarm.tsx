import {useState} from 'react'
import type {Snapshot} from './state'
type AlarmDetails={catch_me?:boolean,locked?:boolean,snoozes_left?:number,snoozed?:boolean,snooze_minutes?:number,preheat_note?:string}
export type Device=Snapshot['status'] & {
 alarm:AlarmDetails
 heating:{target_temperature?:number,preheat_minutes?:number}
 node:{trend?:string,mode?:string,state?:string,press_epoch?:number,rate_c_min?:number,baseline_c?:number,peak_c?:number,drop_c?:number}
 environment:{raw_c?:number,calibrated?:boolean,temperature_offset?:number}
 firmware?:string,wifi?:{ip?:string,rssi?:number},audio?:{volume:number},time_valid?:boolean
 proximity?:{mode?:string,motion_allowed?:boolean,motion_reason?:string,autonomous_ready?:boolean,floor_mode?:boolean,floor_mm?:number,distance_mm?:number}
}
type Props={device:Device,online:boolean,allow:boolean,demo:boolean,busy:boolean,submit:(path:string,body:object,label:string)=>Promise<void>,time:string}
export function Alarm({device,online,allow,demo,busy,submit,time}:Props){
 const {alarm:a,heating:h,audio,proximity:p}=device
 const [catchMe,choose]=useState(a?.catch_me??false)
 const [heat,enable]=useState(!!h?.auto_preheat)
 const locked=a?.locked||!online||busy
 const supported=demo||a?.catch_me!=null
 return <section className="wake">
 <p>Daily · London time · {online?device.time_valid===false?'Clock not synced':time:'Offline'}</p>
 <form onSubmit={e=>{
  e.preventDefault()
  const data=new FormData(e.currentTarget)
  const [hour,minute]=String(data.get('time')).split(':').map(Number)
  const settings={catch_me:catchMe,volume:Number(data.get('volume')),snooze_minutes:catchMe?5:Number(data.get('snooze')),target_temperature:Number(data.get('target')),preheat_minutes:Number(data.get('lead')),auto_heat:heat}
  if(heat&&!confirm('Allow Aubree to request a physical timer press before this daily alarm when the room is cold? Check the timer first.'))return
  submit('alarm',{hour,minute,...(supported?{settings}:{})},'Alarm saved · '+data.get('time'))
 }}>
 <fieldset disabled={locked}>
 <input aria-label="Alarm time" name="time" type="time" required defaultValue={time.includes(':')?time:'07:30'}/>
 <div className="choices">{['Gentle','Catch Me'].map((k,i)=><button type="button" disabled={!supported} key={k} aria-pressed={catchMe===!!i} onClick={()=>choose(!!i)}>{k}</button>)}</div>
 {catchMe?<p>Hold Aubree’s touch sensor for 2 seconds to finish. A tap pauses for 5 minutes, twice. {p?.autonomous_ready?'Floor verified · movement available.':'Stationary sound until floor verified.'}</p>:<p>Wake to music. Stop here or touch Aubree.</p>}
 <label>Volume · up to 55<input name="volume" type="number" min="1" max="55" required defaultValue={audio?.volume||30}/></label>
 {!catchMe&&<label>Snooze · minutes<input name="snooze" type="number" min="1" max="30" required defaultValue={a?.snooze_minutes??5}/></label>}
 <label>Preheat before waking<input type="checkbox" checked={heat} disabled={!supported||(!allow&&!heat)} onChange={e=>enable(e.target.checked)}/></label>
 <label>Target · °C<input name="target" type="number" min="10" max="26" step=".1" required defaultValue={h?.target_temperature??20}/></label>
 <label>Lead · minutes<input name="lead" type="number" min="5" max="180" required defaultValue={h?.preheat_minutes??30}/></label>
 {heat&&(!allow||!h?.control_enabled)&&<p>Check heating permission in Settings.</p>}
 {!supported&&<p>Connect updated firmware for mode and heat settings.</p>}
 <button className="primary" disabled={heat&&!allow}>Save alarm</button>
 </fieldset></form>
 <p>{a?.preheat_note}</p>
 {a?.locked?<p>Physical confirmation required · {a.snoozes_left} snoozes left</p>:(a?.ringing||a?.snoozed?['snooze','stop']:['cancel','test']).map(x=><button key={x} disabled={locked||(x==='snooze'&&!a?.ringing)} onClick={()=>submit('alarm/'+x,x==='snooze'?{minutes:a?.snooze_minutes??5}:{},'Alarm · '+x)}>{x} alarm</button>)}
 {online&&!demo&&<button className="halt" onClick={()=>submit('robot/stop',{},'Emergency stop acknowledged')}>Emergency stop</button>}
 </section>
}
