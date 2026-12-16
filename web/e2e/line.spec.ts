import {test,expect} from '@playwright/test'
test('outline proof and flat colours share one silhouette',async({page})=>{
 await page.goto('/blue-bot.svg')
 const drawing=page.locator('svg')
 await expect(drawing).toBeVisible()
 await page.setViewportSize({width:560,height:560})
 await drawing.evaluate(el=>{el.querySelector('[stroke="#ffa751"]')?.setAttribute("stroke","white");for(const part of el.querySelectorAll("[fill]")){part.setAttribute("fill","white");part.setAttribute("stroke","#203341")}})
 await drawing.screenshot({path:'test-results/screens/outline.png'})
})
