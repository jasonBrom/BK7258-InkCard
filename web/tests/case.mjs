// Production console at loopback, no real devices or browser profile.
import {preview} from 'vite'
import {createRequire} from 'node:module'
import assert from 'node:assert/strict'
const {chromium}=createRequire(import.meta.url)(process.env.PLAYWRIGHT||'playwright')
const server=await preview({preview:{host:'127.0.0.1',port:45297,strictPort:true}})
let browser
try{
  browser=await chromium.launch({headless:true,executablePath:process.env.TEST_BROWSER||undefined,args:['--enable-unsafe-swiftshader']})
  const p=await browser.newPage({locale:'zh-CN',viewport:{width:1440,height:980},deviceScaleFactor:1.25})
  const errors=[]
  p.setDefaultTimeout(12500)
  p.on('pageerror',e=>errors.push(e.message))
  p.on('console',msg=>{if(msg.type()==='error')errors.push(msg.text().slice(0,240))})
  const go=()=>p.goto('http://127.0.0.1:45297/',{waitUntil:'domcontentloaded'})
  const visual=p.locator('.modelFrame')
  const shot=async name=>{
    const path=process.env.SCREEN_DIR
    if(path)await visual.screenshot({path:path+'/id62r-'+name+'.png',animations:'disabled'})
  }
  let release
  const pending=new Promise(ok=>release=ok)
  await p.route('**/*.glb',async route=>{await pending;await route.continue()})
  await go()
  await p.locator('.modelFallback img').waitFor()
  await p.waitForFunction(()=>document.querySelector('.modelFallback img')?.naturalWidth===480)
  await shot('loading')
  release()
  await p.locator('.viewport canvas').waitFor()
  await p.getByRole('button',{name:'切换尼龙颜色'}).waitFor()
  await p.waitForTimeout(450)
  assert.deepEqual(errors,[])
  const canvas=p.locator('.viewport canvas')
  const graphite=await canvas.screenshot()
  await shot('graphite')
  const tone=p.getByRole('button',{name:'切换尼龙颜色'})
  await tone.click()
  assert.equal(await tone.getAttribute('aria-pressed'),'true')
  await shot('ivory')
  assert.ok(!graphite.equals(await canvas.screenshot()))
  await p.getByRole('button',{name:'切换正视图'}).click()
  await shot('front')
  const frame=p.locator('.viewport')
  const box=await frame.boundingBox()
  const x=box.x+box.width/2,y=box.y+box.height/2
  await p.mouse.move(x-122,y)
  await p.mouse.down()
  await p.mouse.move(x+104,y+20,{steps:4})
  await p.mouse.up()
  await shot('rear')
  await p.getByRole('button',{name:'重置视角'}).click()
  await frame.press('ArrowLeft')
  await p.setViewportSize({width:336,height:822})
  await shot('small')
  await p.addInitScript(()=>{
    const get=HTMLCanvasElement.prototype.getContext
    HTMLCanvasElement.prototype.getContext=function(k,...args){return k==='webgl2'?null:get.call(this,k,...args)}
  })
  await p.reload({waitUntil:'networkidle'})
  await p.getByText('正面预览',{exact:true}).waitFor()
  await p.waitForFunction(()=>document.querySelector('.modelFallback img')?.naturalWidth===480)
  await shot('fallback')
  assert.deepEqual(errors,[])
  console.log('PASS ID62R model, slow load, PA12 colors, rotation, reset, keyboard, narrow viewport, no WebGL')
}finally{
  if(browser)await browser.close()
  await new Promise(resolve=>server.httpServer.close(resolve))
}
