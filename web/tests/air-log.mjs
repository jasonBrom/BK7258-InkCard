// Standalone offline regression. Same optional Playwright setup as console.mjs.
import { createRequire } from 'node:module'
import { readFileSync } from 'node:fs'
import assert from 'node:assert/strict'
const { chromium } = createRequire(import.meta.url)(process.env.PLAYWRIGHT || 'playwright')
const browser = await chromium.launch({ headless: true, executablePath: process.env.TEST_BROWSER || undefined })
try {
  const page=await browser.newPage({viewport:{width:1360,height:940},deviceScaleFactor:1.5})
  const errs=[],requests=[]
  page.on('pageerror',e=>errs.push(e.message));page.on('request',r=>{if(!r.url().startsWith('file:'))requests.push(r.url())})
  await page.goto(new URL('../public/air-log.html', import.meta.url).href)
  page.setDefaultTimeout(3500)
  const b=page.locator('#tabs b'), read=id=>page.locator(id).textContent()
  const at=i=>b.nth(i).textContent()
  const verify=async()=>assert.equal(await page.evaluate(()=>document.documentElement.scrollWidth<=window.innerWidth),true)
  await verify();assert.match(await read('#stats'),/46 . 49/)
  await page.locator('canvas').press('Home');assert.equal(await at(0),'—IAQ');assert.equal(await at(1),'22.70°C')
  await page.locator('canvas').press('ArrowRight');assert.match(await read('#cursor'),/00:05:00/)
  await page.locator('canvas').press('End')
  await page.locator('h1').click();await page.mouse.move(666,521);await page.mouse.move(1200,48)
  await page.setViewportSize({width:375,height:812});await verify()
  const upload=async text=>{await page.locator('#file').setInputFiles({name:'AIR2.CSV',mimeType:'text/csv',buffer:Buffer.from(text)});await page.waitForFunction(()=>document.querySelector('#source').innerText==='AIR2.CSV'||document.querySelector('#msg').innerText.includes('找不到'))}
  const make=(t,seq,iaq,f=1)=>[t,seq,f,-250,4056,101212,92771,1,1,iaq,2,0,-1,1,0,1,1,0,0,1,0,0].join(',')
  await upload([make(234567,10,666),make(511111,11,0),make(2198,1,1222,0),'invalid',make(302198,101,-1)].join('\r\n'))
  assert.equal(await page.locator('#session option').count(),2)
  assert.equal(await at(0),'—IAQ');assert.equal(await at(1),'-2.50°C');assert.equal(await at(2),'40.56%');assert.equal(await at(3),'1012.12hPa')
  await page.locator('canvas').press('Home');assert.equal(await at(0),'122.2IAQ');assert.equal(await at(1),'—°C')
  await page.locator('#session').selectOption('0');assert.equal(await at(0),'0.0IAQ')
  await page.locator('#example').click();await upload('12,345,678')
  assert.match(await read('#msg'),/找不到/)
  await page.locator('#example').click();await upload(make(1,1,-1))
  assert.match(await read('#stats'),/没有有效读数/)
  await page.locator('#tabs button').nth(3).click()
  assert.match(await read('#stats'),/1012.12/)
  await page.setViewportSize({width:320,height:740});await verify()
  // Follow the README literally, including its insertion point. Sample the tick labels
  // and the rendered line segments without depending on platform-specific fonts.
  const snippet=readFileSync(new URL('../../README.md',import.meta.url),'utf8').split(/\r?\n/).find(s=>s.startsWith("['IAQ 校准"))
  assert.ok(snippet)
  const html=readFileSync(new URL('../public/air-log.html',import.meta.url),'utf8')
  await page.goto('about:blank')
  await page.setContent(html.replace("  ['温度',",snippet+"\n  ['温度',"))
  await page.evaluate(()=>{
    const ctx=document.querySelector('canvas').getContext('2d')
    window.labels=[];window.samples=[]
    const text=ctx.fillText.bind(ctx), line=ctx.lineTo.bind(ctx)
    ctx.fillText=(str,...rest)=>{if(!str.includes(':'))labels.push(str);text(str,...rest)}
    ctx.lineTo=(x,y)=>{if(ctx.strokeStyle==='#fff100')samples.push([x,y]);line(x,y)}
  })
  await page.locator('#tabs button').nth(1).click()
  await verify()
  const {labels,samples}=await page.evaluate(()=>({labels,samples}))
  assert.deepEqual(labels.slice(-4),['0','1','2','3'])
  assert.ok(samples.length>=49)
  assert.ok(samples.slice(1).every(([x,y],i)=>x===samples[i][0]||y===samples[i][1]))
  await page.locator('canvas').press('Home');assert.equal(await at(1),'0级')
  await page.locator('canvas').press('End');assert.equal(await at(1),'3级')
  assert.deepEqual(errs,[]);assert.deepEqual(requests,[])
  console.log('OK | 3 widths, arrow, missing/zero/separate flags, reset, corrupt data, single, README calibration steps, 0 network')
} finally {
   await browser.close()
}
