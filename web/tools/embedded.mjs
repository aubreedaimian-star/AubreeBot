import {chromium} from '@playwright/test'
import {readFile} from 'node:fs/promises'
import assert from 'node:assert/strict'
const html=(await readFile('../firmware/CompanionRobot/dashboard_html.h','utf8')).split('R"HTML(')[1].split(')HTML"')[0]
const browser=await chromium.launch({channel:'chrome'})
try{
 const page=await browser.newPage({viewport:{width:390,height:844},serviceWorkers:'block'})
 const errors=[],events=[]
 page.on('pageerror',e=>{errors.push(String(e));console.error(e)})
 const status={state:'IDLE',expression:'gentle',environment:{valid:true,temperature:20,raw_c:20,temperature_offset:0,humidity:48,age_s:1},alarm:{hour:7,minute:30,enabled:true,catch_me:true,next:'07:30'},heating:{auto_preheat:false,control_enabled:true,press_allowed_now:true,presses_today:0,cooldown_s:0,target_temperature:20,preheat_minutes:30},node:{configured:true,reachable:true,radiator_valid:true,radiator_c:21,age_s:1,verdict:'none',state:'IDLE',mode:'robot',trend:'stable',press_allowed:true},proximity:{mode:'manual',motion_allowed:true,available:true,fresh:true,distance_mm:82,floor_mm:82,edge_guard:true,obstacle_guard:true},audio:{volume:25},bot:{},wifi:{},insight:{}}
 let online=true
 await page.route('**/*',async r=>{
  const req=r.request(),url=new URL(req.url()).pathname
  if(url==='/')return r.fulfill({contentType:'text/html',body:html})
  if(req.method()==='POST')events.push([url,req.postDataJSON()])
  if(url==='/api/floor' && req.postDataJSON().action==='floor_mode'){
   Object.assign(status.proximity,{floor_mode:req.postDataJSON().enabled, floor_mm:null, min_mm:20, max_mm:1000, autonomous_ready:false, motion_allowed:true})
  }
  if(url==='/api/status'&&!online)return r.fulfill({status:503,json:{}})
  return r.fulfill({json:url==='/api/status'?status:url==='/api/events'?[]:{points:[],mornings:[],success:true,ticket:32}})
 })
 await page.goto('http://127.0.0.1:4278/')
 page.setDefaultTimeout(4000)
 await page.waitForTimeout(700)
 console.log((await page.locator('body').innerText()).slice(0,450))
 for(const sel of ['#prefs','nav button:nth-child(3)','nav button:nth-child(4)','nav button:nth-child(2)','#pet']){
  await page.locator(sel).click()
  const width=await page.evaluate(()=>document.documentElement.scrollWidth)
  if(width>390)errors.push([sel,width])
 }
 await page.locator('#ground').check()
 await page.getByText('Manual · flat floor only',{exact:false}).waitFor()
 assert(await page.locator('#unlock').isHidden())
 assert(await page.locator('#cal').isHidden())
 assert(await page.locator('#walk').isDisabled())
 assert(await page.locator('[data-dir=backward]').isEnabled())
 const button=page.locator('#fwd')
 await button.scrollIntoViewIfNeeded()
 await button.hover();await page.mouse.down();await page.waitForTimeout(460);await page.mouse.up()
 await page.waitForTimeout(180)
 console.log(events)
 online=false
 await page.waitForTimeout(4100)
 console.log(await page.locator('#link').innerText())
 assert.deepEqual(errors,[])
 assert(events.some(([,v])=>v.action==='pulse'))
 assert(events.some(([,v])=>v.action==='release'))
 assert(await button.isDisabled())
 console.log('PASS embedded dashboard')
}finally{await browser.close()}
