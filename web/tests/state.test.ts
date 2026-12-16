import {it,expect} from 'vitest'
import {sample,read} from '../src/state'
for(const key of ['normal','offline','watching','accepted','no_rise','sensor error','busy','denied','cooldown','alarm','confirmed']){
 it(key,()=>{const s=sample(key);expect(read(s).result==='Rise confirmed').toBe(key==='confirmed')})
}
for(const change of [{age_s:22},{radiator_c:null},{radiator_valid:false},{reachable:false},{max_rise_c:1.9},{configured:false},{verdict:'none',last_press_http:202}]){
 it(JSON.stringify(change),()=>{const s=sample('confirmed');Object.assign(s.status.node,change);s.status.environment.temperature=35;expect(read(s).result).not.toBe('Rise confirmed')})
}
it('expires without polling',()=>expect(read(sample('confirmed'),Date.now()+50000).can).toBe(false))
