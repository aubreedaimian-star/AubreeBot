import {preview} from 'vite'
import {chromium} from '@playwright/test'
import assert from 'node:assert/strict'
const server=await preview({preview:{host:'127.0.0.1',port:4289,strictPort:true}})
const browser=await chromium.launch({channel:process.env.CHROME_CHANNEL||'chrome'})
try{
 const page=await browser.newPage({viewport:{width:390,height:844},isMobile:true,hasTouch:true})
 const errors=[],requests=[]
 page.on('pageerror',err=>console.error(err)||errors.push(String(err)))
 const click=name=>page.getByRole('button',{name,exact:true}).first().click({timeout:9000})
 const shot=async name=>{await page.waitForTimeout(440);await page.screenshot({path:(process.env.CAPTURE_DIR||'test-results')+'/'+name+'.png',fullPage:true})}
 const url='http://127.0.0.1:4289/'
 await page.route('**/api/v1/**',r=>{requests.push(r.request().method());return r.fulfill({json:{online:false,status:{},pairing:true,paired:false}})})
 await page.goto(url)
 await page.locator('.robot').waitFor({timeout:12000})
 await shot('Aubree-offline')
 await click('Settings')
 await page.getByText('Connect to Aubree').waitFor({timeout:9000})
 await page.goto(url+'?demo')
 await shot('Aubree-home-demo')
 await click('Alarm')
 await click('Catch Me')
 await shot('Aubree-alarm-demo')
 await click('Save alarm')
 await click('Home')
 await click('Pet Aubree')
 await click('Pet on screen')
 await click('Heat room')
 await click('Confirm one press')
 await page.getByLabel('Demo scenario').selectOption('confirmed')
 await click('Insights')
 await shot('Aubree-insights-demo')
 for(const w of [320,390,768,1024,1440]){
  await page.setViewportSize({width:w,height:844})
  for(const tab of ['Home','Alarm','Insights','Settings']){
   await click(tab)
   await page.waitForTimeout(100)
   const width=await page.evaluate(()=>document.documentElement.scrollWidth)
   if(width>w)errors.push([w,tab,width])
   if(tab==='Home'&&w===1440)await shot('Desktop-demo')
  }
 }
 assert(!requests.includes('POST'))
 assert.deepEqual(errors,[])
 console.log('PASS mobile, desktop, offline, isolated demo, navigation and actions')
}finally{await browser.close();server.httpServer.close()}
