import {useState} from 'react'
export type LinkInfo={pairing?:boolean,paired?:boolean,error?:string,hold_s?:number,outcome_unknown?:boolean}
export function Pair({api,done}:{api:(path:string,body?:object)=>Promise<any>,done:()=>void}){
 const [robot,setRobot]=useState(''),[info,setInfo]=useState(''),[busy,lock]=useState(false)
 const [port,select]=useState('COM6'),[report,show]=useState('')
 async function readUsb(){
  lock(true);show('Reading robot…')
  try{
   const s=await api('usb/read',{port})
   if(s.robot)setRobot(s.robot)
   show(new Date().toLocaleTimeString()+' · '+s.state+' · '+s.face+' · '+(s.robot||'Wi-Fi offline')+' · '+(s.temperature==null?'No room sample':s.temperature+' °C · '+s.humidity+'% RH')+' · HeaterNode · '+s.node)
  }catch(err){show(err instanceof Error?err.message:'USB unavailable')}finally{lock(false)}
 }
 return <section className="pair"><h2>Connect to Aubree</h2>
 <p>Join the same Wi-Fi as your robot. Use its Dashboard IP from the serial monitor.</p>
 <form autoComplete="off" onSubmit={async e=>{
   e.preventDefault()
   const form=e.currentTarget, fields=new FormData(form)
   lock(true);setInfo('Reading robot status…')
   try{
    await api('connect',{robot,password:fields.get('password'),supervised:fields.has('supervised')})
    form.reset();done()
   }catch(error){setInfo(error instanceof Error?error.message:'Could not connect')}finally{lock(false)}
 }}>
 <fieldset disabled={busy}><legend>Companion Robot</legend>
 <label>Dashboard IP<input value={robot} onChange={e=>setRobot(e.target.value)} required placeholder="IPv4 · e.g. 172.20.10.3" inputMode="decimal"/></label>
 <label>WEB_PASSWORD<input name="password" type="password" autoComplete="new-password" minLength={8} required/></label></fieldset>
 <aside><img src="/blue-mark.svg" alt=""/><h3>Robot → HeaterNode</h3><p>Aubree checks the radiator and enforces the heating limits. Enter only the robot password here.</p></aside>
 <label className="supervise"><input name="supervised" type="checkbox"/> Allow supervised timer requests for this session</label>
 <small>Connecting only reads status. Each physical press requires a separate confirmation. Automatic preheat stays under firmware control.</small>
 <p role="status">{info}</p><button disabled={busy} className="primary">Connect robot</button>
 </form>
 <details className="usb"><summary>USB diagnostics · Windows</summary>
 <p>Choose the robot’s own port. Close its serial monitor first. This reads one snapshot and fills the Dashboard IP.</p>
 <div className="line"><input aria-label="Robot COM port" value={port} onChange={e=>select(e.target.value.toUpperCase())}/><button onClick={readUsb} disabled={busy}>Read robot via USB</button></div>
 <p aria-live="polite">{report}</p></details></section>
}
