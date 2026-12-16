import {useEffect,useState} from 'react'
import {Buddy} from './Story'
import {motion,useReducedMotion} from 'motion/react'
import clips from './clips.json'
export const faces=Object.keys(clips).filter(k=>!clips[k as keyof typeof clips].hardware_gate&&k!=='heating')
export function Icon({id}:{id:string}){return <img className="icon" src={'/art/icons/icon-'+id+'.svg'} alt=""/>}
export function Room({tide,cloud,scene,prop,face,act,words}:{tide:boolean,cloud:boolean,words:string,scene:string,prop:string,face:string,act:(x:string)=>void}){
 const still=useReducedMotion()
 const key=(Object.hasOwn(clips,face)?face:'idle') as keyof typeof clips
 const clip=clips[key]
 const [frame,set]=useState(0)
 useEffect(()=>{
  set(0)
  if(matchMedia('(prefers-reduced-motion: reduce)').matches)return
  let i=0,t:number
  function step(){
   set(i)
   const delay=clip.durations_ms[i]*(key==='idle'&&i<3?.5+Math.random()*1.7:1)
   i++
   if(i===clip.frame_count){if(!clip.loop)return;i=0}
   t=window.setTimeout(step,delay)
  }
  step()
  return ()=>clearTimeout(t)
 },[key])
 return <div className={'window '+(tide?'tide '+scene:cloud?'cloud '+scene:'')}><div className="scene">{tide&&<svg aria-hidden="true" width="0" height="0" style={{position:"absolute"}}><filter id="oled-blue" colorInterpolationFilters="sRGB"><feColorMatrix type="matrix" values=".12 0 0 0 0  0 .91 0 0 0  0 0 1 0 0  0 0 0 1 0"/></filter></svg>}
 <img className="bg" alt={tide?'Seaside studio':cloud?'Cloudpost Observatory':'Aubree’s cottage'} src={tide?'/tide-'+scene+'.svg':cloud?'/art/cloud/'+scene+'.webp':'/art/scenes/scene-room-'+scene+'.webp'}/>
 {prop!=='none'&&<img className={"prop "+prop} alt={prop} src={'/art/props/prop-'+prop+'.png'}/>}
 <div className="dust" aria-hidden="true">{Array.from({length:12},(_,i)=><i key={i} style={{left:(4+i*17%77)+'%',top:(16+i*29%60)+'%',animationDelay:-i*1.7+'s'}}/>)}</div>
 <button className="spot lamp" aria-label="Toggle room lighting" onClick={()=>act('Lamp')}/>
 {cloud&&<><button className="spot lens" aria-label="Look through the telescope" onClick={()=>act('Telescope')}/><button className="spot book" aria-label="Open field journal" onClick={()=>act('Diary')}/></>}
 <Buddy reply={()=>act('Pip')}/>
 <button className="spot radiator"  aria-label="Radiator details" onClick={()=>act('Environment')}/>
 <button className="spot clock" aria-label="Set alarm" onClick={()=>act('Alarm')}/>
 <button aria-label="Pet Aubree" className={'robot '+(key==='shy'?'pet':'')} onClick={()=>act('Pet')}>
 <motion.span className="plush" whileHover={still?undefined:{rotate:-3,y:-4}} whileTap={still?undefined:{scaleX:1.06,scaleY:.91,rotate:2}} transition={{type:'spring',stiffness:380,damping:14}}><img className="body" alt="" src={tide?'/blue-bot.svg':cloud?'/art/cloud/scout.webp':'/art/characters/character-robot-front-blank.png'}/>
 <img className="face" alt={key} src={'/oled/bitmaps/'+key+'/'+String(frame%clip.frame_count).padStart(2,'0')+'.png'}/></motion.span></button>
 <motion.div className="words" key={words} initial={still?false:{opacity:0,marginBottom:-8}} animate={{opacity:1,marginBottom:0}} transition={{duration:.22}}>{words}</motion.div>
 </div></div>
}

