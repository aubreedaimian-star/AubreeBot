import {ReferenceLine,LineChart,Line,ResponsiveContainer,XAxis,YAxis,Tooltip,CartesianGrid} from 'recharts'
export type Point={at:number,room:number|null,node:number|null,rh:number|null,press?:number}
export const time=(t:number)=>new Date(t).toLocaleTimeString('en-GB',{hour:'2-digit',minute:'2-digit'})
export function History({rows,demo,baseline}:{rows:Point[],demo:boolean,baseline?:number|null}){
 const night=rows.filter(p=>new Date(p.at).getHours()>=22||new Date(p.at).getHours()<7).filter(p=>p.room!=null)
 function save(){
  const csv=['source,observed_utc,room_C,humidity_pct,radiator_C',...rows.map(p=>[demo?'SIMULATED':'robot',new Date(p.at).toISOString(),p.room,p.rh,p.node].join(','))].join('\n')
  const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([csv],{type:'text/csv'}));a.download=demo?'simulated.csv':'observations.csv';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),500)
 }
 return <section><div className="line"><h2>Temperature history</h2><button disabled={!rows.length} onClick={save}>Export CSV</button></div>
 <p>Robot SHT3X (corrected) · sage &nbsp; / &nbsp; Room DHT22 · terracotta &nbsp; °C · Humidity blue % · Timer press dashed {demo?'· simulated':''}</p>
 {rows.length>1?<div style={{height:205}}><ResponsiveContainer><LineChart data={rows} margin={{right:26,top:10}}><CartesianGrid vertical={false} stroke="#dfded3"/><XAxis type="number" domain={['dataMin','dataMax']} dataKey="at" tickFormatter={time} minTickGap={36}/><YAxis width={56} tickFormatter={v=>Number(v).toFixed(1)} domain={['auto','auto']}/><YAxis yAxisId="rh" orientation="right" domain={[0,100]} width={34}/><Line yAxisId="rh" dataKey="rh" stroke="#49779c" dot={false} isAnimationActive={false}/>{[...new Set(rows.map(r=>r.press))].map(x=>x?<ReferenceLine key={x} x={x} stroke="#8b412a" strokeDasharray="4 4"/>:null)}<Tooltip labelFormatter={x=>time(Number(x))}/>{baseline!=null&&<ReferenceLine y={baseline+2} ifOverflow="extendDomain" stroke="#88432e" strokeDasharray="5 4" label={{value:'Target '+(baseline+2).toFixed(1)+' °C',position:'insideTopLeft',fill:'#77452e'}}/>}<Line dot={rows.length<60} dataKey="room" stroke="#426954" strokeWidth={2} isAnimationActive={false}/><Line dot={rows.length<60} dataKey="node" stroke="#b55330" strokeWidth={2} isAnimationActive={false}/></LineChart></ResponsiveContainer></div>:<p>Waiting for two observations.</p>}
 <h3>Overnight environment · 22:00–07:00</h3>
 <p>{night.length?night.length+' observations · '+(night.reduce((a,p)=>a+Number(p.room),0)/night.length).toFixed(1)+' °C mean · '+Math.round(night.reduce((a,p)=>a+Number(p.rh),0)/night.length)+'% RH':'No night readings in this record.'} Room conditions only. Sleep duration is unmeasured.</p></section>
}
