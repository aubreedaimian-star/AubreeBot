import {preview} from 'vite'
import {chromium} from '@playwright/test'
import assert from 'node:assert/strict'
const server=await preview({preview:{host:'127.0.0.1',port:4288,strictPort:true}})
const browser=await chromium.launch({channel:'chrome'})
try{
 const page=await browser.newPage({viewport:{width:390,height:844},isMobile:true,hasTouch:true,serviceWorkers:'block'})
 const errors=[],events=[]
 page.setDefaultTimeout(4000)
 page.on('pageerror',e=>{errors.push(String(e));console.error(e)})
 const status={state:'IDLE',expression:'gentle',environment:{valid:true,temperature:20,raw_c:20,temperature_offset:0,humidity:48,age_s:1},alarm:{hour:7,minute:30,enabled:true,catch_me:false,next:'07:30'},heating:{auto_preheat:false,control_enabled:true,press_allowed_now:true,presses_today:0,cooldown_s:0,target_temperature:20,preheat_minutes:30},node:{configured:true,reachable:true,radiator_valid:true,radiator_c:21,age_s:1,verdict:'none',last_press_http:0,state:'IDLE',mode:'robot',trend:'stable',press_allowed:true},proximity:{mode:'manual',motion_allowed:true,available:true,fresh:true,distance_mm:82,floor_mm:82,edge_guard:true,obstacle_guard:true,autonomous_ready:true,floor_mode:true},audio:{volume:25},bot:{},wifi:{},insight:{}}
 await page.route('**/api/v1/**',async r=>{
  const req=r.request(),url=new URL(req.url()).pathname.slice(8)
  if(req.method()==='POST')events.push([url,req.postDataJSON()])
  return r.fulfill({json:url==='robot/status'?{status,pairing:true,paired:true,online:true,heating_available:true,updated_at:new Date().toISOString()}:{success:true,ticket:32}})
 })
 page.on('dialog',dialog=>dialog.accept())
 const click=name=>page.getByRole('button',{name,exact:true}).first().click()
 await page.goto('http://127.0.0.1:4288/')
 await page.getByText('Live · connected').waitFor()
 await click('Pet Aubree')
 for(const dir of ['forward','left','right','backward','Hold to explore']){
  const button=page.getByRole('button',{name:dir,exact:true})
  await button.scrollIntoViewIfNeeded()
  await button.hover();await page.mouse.down();await page.waitForTimeout(280);await page.mouse.up()
  await page.waitForTimeout(130)
 }
 for(const name of ['stay','manual','STOP','Show expression','Close','Alarm','Catch Me','Save alarm','Settings','Apply offset','Recalibrate','local','Home','Heat room','Confirm one press'])await click(name)
 await page.waitForTimeout(300)
 console.log(events.map(([u,b])=>b.action||u))
 assert.deepEqual(errors,[])
 for(const name of ['robot/stop','robot/expression','alarm','settings/device','robot/floor','node/mode','heating/request'])assert(events.some(([url])=>url===name),name)
 for(const direction of ['forward','left','right','backward','explore'])assert(events.some(([,b])=>b.action==='pulse'&&b.direction===direction),direction)
 assert.equal(events.filter(([,body])=>body.action==='release').length,5)
 assert(events.find(([url])=>url==='alarm')[1].settings.catch_me)
 console.log('PASS controls, modes, alarm, calibration and supervised heating')
}finally{await browser.close();server.httpServer.close()}
