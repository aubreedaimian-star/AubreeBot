import {test,expect} from '@playwright/test'
test('blue shell and original expressions',async({page})=>{
 await page.emulateMedia({reducedMotion:'reduce'})
 await page.goto('/?demo')
 const bot=page.getByRole('button',{name:'Pet Aubree'})
 for(const face of ['gentle','content','sleep']){
  await page.getByRole('button',{name:'Settings',exact:true}).click()
  await page.getByRole('button',{name:face,exact:true}).click()
  await expect(bot.locator('.face')).toHaveAttribute('alt',face)
  await expect(bot.locator('.body')).toHaveAttribute('src','/blue-bot.svg')
  await bot.evaluate(async el=>Promise.all(Array.from(el.querySelectorAll('img'),im=>im.decode())))
  await bot.screenshot({path:'test-results/screens/blue-'+face+'.png'})
  if(face==='gentle')await page.screenshot({path:'test-results/screens/blue-room.png'})
 }
})
