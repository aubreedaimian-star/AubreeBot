import {test,expect} from '@playwright/test'
import {sample} from '../src/state'
test('only the robot signs in and receives commands',async({page})=>{
 let paired=false
 const posts:Record<string,any>[]=[]
 await page.route('**/api/v1/**',route=>{
  const path=route.request().url().split('/').pop()
  if(route.request().method()==='POST')posts.push({path,...route.request().postDataJSON()})
  if(path==='connect')paired=true
  if(path==='disconnect')paired=false
  return route.fulfill({json:path==='status'?{pairing:true,paired,...(paired?sample('confirmed'):{online:false,status:{}})}:{connected:paired,ticket:17}})
 })
 await page.goto('/')
 await page.getByRole('button',{name:'Settings',exact:true}).click()
 await expect(page.getByText('Connect to Aubree')).toBeVisible()
 for(const width of [1280,375]){
  await page.setViewportSize({width,height:810})
  await page.screenshot({path:'test-results/screens/connect-'+width+'.png',fullPage:true})
  expect(await page.evaluate(()=>document.documentElement.scrollWidth)).toBeLessThanOrEqual(width)
 }
 await page.getByLabel('Dashboard IP').fill('192.168.1.5')
 await page.getByLabel('WEB_PASSWORD').fill('dummy1234')
 await page.getByText('Connect robot',{exact:true}).click()
 await page.locator('nav').getByText('Insights').click()
 expect(Object.keys(posts[0]).sort()).toEqual(['password','path','robot','supervised'])

 await expect(page.locator('.verify h2')).toHaveText('Rise confirmed')
 await page.getByRole('button',{name:'Settings',exact:true}).click()
 await expect(page.locator('.connectionStatus b')).toHaveText(['Online','Online'])
 await page.getByRole('button',{name:'Home',exact:true}).click()
 await page.getByRole('button',{name:'Pet Aubree'}).click()
 await page.getByText('Show expression').click()
 await expect(page.locator('.remote output')).toContainText('accepted')
 await page.getByText('forward',{exact:true}).hover()
 await page.mouse.down()
 await expect.poll(()=>posts.some(b=>b.action==='pulse')).toBe(true)
 await page.mouse.up()
 await page.getByText('STOP',{exact:true}).click()
 await expect(page.locator('.remote output')).toContainText('acknowledged')
 expect(posts[1]).toEqual({path:'expression',expression:'gentle'})
 expect(posts[2]).toMatchObject({path:'drive',action:'prepare',direction:'forward'})
 expect(posts.some(b=>b.action==='release'&&b.ticket===17)).toBeTruthy()
 expect(posts.at(-1)).toEqual({path:'stop'})
 await page.getByRole('button',{name:'Close'}).click()
 await page.getByRole('button',{name:'Settings',exact:true}).click()
 expect(await page.evaluate(()=>document.documentElement.scrollWidth)).toBeLessThanOrEqual(375)
 await page.getByText('Disconnect robot').click()
 await page.getByRole('button',{name:'Settings',exact:true}).click()
 await expect(page.getByText('Connect to Aubree')).toBeVisible()
})
