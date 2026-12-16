import {useState,useRef,useEffect} from 'react'
const moods='happy excited sleepy sleeping surprised shy cold thinking heating target_ok wifi_ok curious content angry sad waking gentle mischievous annoyed bashful'.split(' ')
import type {Device} from "./Alarm"
type Props={online:boolean,status:Device & {motor?:string},api:(path:string,body:object)=>Promise<unknown>}
export function Controls({online,status,api}:Props){
 const [mood,choose]=useState('gentle'),[vol,volume]=useState<number|null>(null),[busy,setBusy]=useState(false),[note,say]=useState('')
 const seq=useRef(0),current=online?status.audio?.volume:null
 async function send(path:string,body:object){
  const stop=path==='robot/stop'
  if(!stop&&(busy||!online))return
  const id=++seq.current
  setBusy(true);say(stop?'Sending stop…':'Sending…')
  try{
   await api(path,body)
   if(path==='robot/motor')await new Promise(r=>setTimeout(r,1000))
   if(id===seq.current)say(stop?'Robot acknowledged stop.':'Robot accepted command. Check the device.')
  }catch(error){if(id===seq.current)say((error instanceof Error?error.message:'Unknown outcome')+' · No retry. Check the robot.')}
  finally{if(id===seq.current)setBusy(false)}
 }
 const p=status.proximity
 const active=useRef<{ticket?:number,direction:string}|null>(null)
 function release(){
  const ticket=active.current?.ticket
  active.current=null
  if(ticket)void api('robot/drive',{action:'release',ticket}).catch(()=>say('Release unconfirmed · check robot'))
 }
 useEffect(()=>{
  window.addEventListener('blur',release)
  document.addEventListener('visibilitychange',release)
  return ()=>{release();window.removeEventListener('blur',release);document.removeEventListener('visibilitychange',release)}
 },[])
 useEffect(()=>{if(!online)release()},[online])
 async function hold(direction:string){
  if(!online||active.current?.direction===direction)return
  if(active.current&&direction!=='explore'&&active.current.direction!=='explore'){
   active.current.direction=direction
   return
  }
  release()
  const token:{ticket?:number,direction:string}={direction}
  active.current=token
  say('')
  try{
   const {ticket}=await api('robot/drive',{action:'prepare',direction,ground:!!p?.floor_mode}) as {ticket:number}
   token.ticket=ticket
   if(active.current!==token){await api('robot/drive',{action:'release',ticket});return}
   let seq=0
   while(active.current===token){
    await api('robot/drive',{action:'pulse',ticket,seq:++seq,direction:token.direction})
    await new Promise(r=>setTimeout(r,90))
   }
  }catch{if(active.current===token){release();say('Drive unavailable. Check the surface and connection.')}}
 }
 const step=(direction:string)=><button data-dir={direction} style={{touchAction:'none'}} disabled={!online||busy||p?.motion_allowed===false||p?.mode==='stay'||direction==='backward'&&!p?.floor_mode||direction==='explore'&&!p?.autonomous_ready} onPointerDown={e=>{if(e.isPrimary&&e.button===0){e.preventDefault();e.currentTarget.setPointerCapture(e.pointerId);hold(direction)}}}
 onPointerMove={e=>{if(!e.currentTarget.hasPointerCapture(e.pointerId))return
 const next=document.elementFromPoint(e.clientX,e.clientY) as HTMLButtonElement|null
 if(next?.dataset.dir&&!next.disabled)hold(next.dataset.dir);else release()}}
 onLostPointerCapture={release} onPointerUp={release} onPointerCancel={release} onBlur={release}
 onKeyDown={e=>{if([' ','Enter'].includes(e.key)&&!e.repeat)hold(direction)}} onKeyUp={release}>{direction==='explore'?'Hold to explore':direction}</button>
 return <section className="remote"><h2>Robot controls</h2>
 <div><p>Hold to move. Slide to turn. Release to stop.</p>
 {['manual','stay'].map(mode=><button key={mode} disabled={!online||busy||mode==='explore'&&!p?.autonomous_ready} aria-pressed={mode===p?.mode} onClick={()=>send('robot/drive',{action:'mode',mode})}>{mode}</button>)}
 {p?.floor_mode!=null&&<div>
 <button disabled={!online||busy} aria-pressed={p.floor_mode} onClick={()=>{release();send('robot/floor',{action:'floor_mode',enabled:!p.floor_mode})}}>{p.floor_mode?'Switch to desk':'Switch to floor'}</button>
 <p>{p.floor_mode?(status.firmware==='companion-v7.0.1'?'Floor · manual 20–1000 mm. Keep away from stairs and ledges.':'Floor · check firmware range before driving.'):'Desk · edge protection active'}</p>
 </div>}
 {step('explore')}<p>{online?p?.motion_reason:'Offline'}</p>
 <div className="pad">{step('forward')}{step('left')}<button className="halt" onClick={()=>{release();send('robot/stop',{})}}>STOP</button>{step('right')}{step('backward')}</div>
 <p>Motor · {online?status.motor||'Unknown':'Unknown'}</p></div>
 <div><label>OLED · {online?status.expression||'Unknown':'Unknown'}<select value={mood} onChange={e=>choose(e.target.value)}>{moods.map(m=><option key={m}>{m}</option>)}</select></label>
 <button disabled={busy||!online} onClick={()=>send('robot/expression',{expression:mood})}>Show expression</button>
 <p>Volume · {current??'—'} / 55</p><input type="range" aria-label="New volume" min={0} max={55} value={vol??current??0} onChange={e=>volume(+e.target.value)}/>
 <button disabled={busy||!online||vol===null} onClick={()=>send('settings/device',{volume:vol})}>Set volume {vol??''}</button></div>
 <output>{note}</output></section>
}
