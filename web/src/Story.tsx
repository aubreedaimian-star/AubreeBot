import {useState} from 'react'
import {Icon} from './Room'
export function Story({events,add}:{events:string[],add:(s:string)=>void}){
 const [filter,set]=useState('All')
 const groups:Record<string,RegExp>={All:/.*/,Heat:/press|heat|watch|rise|node|request|DHT|denied/i,Alarms:/alarm|snooze/i,Notes:/Note ·/}
 const list=events.filter(x=>groups[filter].test(x))
 return <div className="journal"><div><div className="options">{Object.keys(groups).map(k=><button key={k} aria-pressed={filter===k} onClick={()=>set(k)}>{k}</button>)}</div>
 <form onSubmit={e=>{e.preventDefault();const t=e.currentTarget;const note=String(new FormData(t).get('note')).trim();if(note){add('Note · '+note);set('All');t.reset()}}}><input name="note" aria-label="New diary note" maxLength={180} placeholder="A thought to keep…" required/><button className="ink">Save note</button></form>
 {!list.length&&<p>Nothing here yet. Save a note or visit Aubree.</p>}
 {list.map((x,i)=><article key={i}><Icon id={groups.Heat.test(x)?'heating':groups.Alarms.test(x)?'alarm':groups.Notes.test(x)?'diary':'heart'}/><div><small>{x.split(' · ')[0]}</small><div>{x.split(' · ').slice(1).join(' · ')}</div></div></article>)}</div>
 <aside className="stamp"><img src="/pip.svg" alt=""/><h2>Field notes</h2>Saved on this browser.<br/>Your own little archive.</aside></div>
}
export function Buddy({reply}:{reply:()=>void}){
 return <button className="pip" aria-label="Say hello to Pip" onClick={reply}><img src="/pip.svg" alt=""/></button>
}
