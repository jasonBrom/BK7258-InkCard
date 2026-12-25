// Browser smoke test for the USB configuration flow. Local demo only.
import {preview} from 'vite'
import {createRequire} from 'node:module'
import assert from 'node:assert/strict'
import {randomBytes} from 'node:crypto'
const {chromium}=createRequire(import.meta.url)(process.env.PLAYWRIGHT||'playwright')
const server=await preview({preview:{host:'127.0.0.1',port:45294,strictPort:true}})
let browser
try {
  browser=await chromium.launch({headless:true,executablePath:process.env.TEST_BROWSER||undefined})
  const p=await browser.newPage({locale:'zh-CN',viewport:{width:1380,height:920}})
  p.setDefaultTimeout(8500)
  const errors=[]
  p.on('pageerror',e=>errors.push(e.message))
  const requests=[]
  p.on('request',r=>requests.push(r.url()))
  await p.addInitScript(()=>{
    let ready=false,route,enabled=false,dest
    window.mygo={async call(method,arg){
      if(method==='Bridge.Current')return JSON.stringify({method:'serial',target:'COM99',slot:0})
      if(method==='Bridge.Disconnect')return ''
      if(method!=='Bridge.Frame')throw Error('Unexpected '+method)
      const raw=Uint8Array.from(arg.match(/../g).map(s=>parseInt(s,16)))
      const out=new Uint8Array(192),v=new DataView(out.buffer)
      out.set([68,0,raw[1],1])
      if(raw[1]===0){
        v.setUint32(4,0x40100,true)
        v.setUint32(16,256|1<<17|1<<27|(+ready<<28)|(+enabled<<29),true)
        out[20]=1
        v.setUint32(24,3980,true)
      }else if(raw[1]===20){
        out[4]=1
      }else if(raw[1]===2&&raw[2]===6){
        if(!ready||raw[3]!==+!enabled||raw[4]!==+enabled||
          String.fromCharCode(...raw.subarray(8,12))!=='IHW1')throw Error('invalid Wi-Fi switch')
        enabled=!enabled
      }else if(raw[1]===19){
        if(raw[2]===1){
          route=new Uint8Array(await crypto.subtle.digest('SHA-256',raw.slice(12,44))).slice(0,8)
          dest=raw.slice(4,10);ready=true;enabled=false
        }else if(raw[2]===2)ready=enabled=false
        if(ready){
          out.set([1,+enabled,enabled?3:0],4);out.set(dest,8);out.set(route,16)
          if(enabled){
            v.setUint32(24,12,true);v.setUint32(28,12,true)
            v.setUint32(40,4900,true);v.setUint32(44,56000,true)
          }
        }
      }else throw Error('Unexpected command')
      return Array.from(out,b=>b.toString(16).padStart(2,'0')).join('')
    }}
  })
  await p.goto('http://127.0.0.1:45294/#settings',{waitUntil:'networkidle'})
  const button=(name,scope=p)=>scope.getByRole('button',{name,exact:true})
  const addr=p.getByLabel('Home Assistant 局域网地址'),key=p.getByLabel('InkCard 配对码')
  const secret=randomBytes(32).toString('hex')
  await p.getByText('上报配对与状态',{exact:true}).click()
  await addr.fill('http://192.168.1.20:8123')
  await key.fill(secret)
  await button('写入卡片').click()
  await p.getByText('已配对，等待在卡片上开启',{exact:true}).waitFor()
  assert.equal(await key.inputValue(),'')
  assert.ok(!await p.evaluate(s=>[JSON.stringify(localStorage),JSON.stringify(sessionStorage),document.body.innerText,location.href].some(v=>v.includes(s)),secret))
  await p.getByRole('checkbox',{name:'Wi-Fi 上报'}).click()
  await p.getByText('Wi-Fi 上报已开启',{exact:true}).waitFor()
  await button('读取状态').click()
  await p.getByText('已收到回执',{exact:true}).waitFor()
  await p.getByText('12 / 12',{exact:true}).waitFor()
  await p.locator('.msg[role=status]').waitFor({state:'hidden',timeout:13000})
  for(const width of [1440,940,390,320]){
    await p.setViewportSize({width,height:844})
    const over=await p.evaluate(()=>[document.documentElement,...document.querySelectorAll('.homeForm,.homeForm .actions,.homeForm .batteryPeriod')].filter(x=>x.scrollWidth>x.clientWidth+2).map(x=>x.className||'body'))
    assert.deepEqual(over,[])
    if(process.env.SCREEN_DIR)await p.locator('.homeForm').locator('..').screenshot({path:process.env.SCREEN_DIR+'/push-'+width+'.png',animations:'disabled'})
  }
  await button('移除配对').click()
  await button('移除配对',p.locator('dialog[open]')).click()
  await p.getByText('尚未配对',{exact:true}).waitFor()
  assert.ok(requests.every(x=>(x.startsWith('http://127.0.0.1:45294/')||x.startsWith('data:')||x.startsWith('blob:'))&&!x.includes(secret)))
  assert.deepEqual(errors,[])
  console.log('PASS wired HA settings, no persisted key, acknowledged status, four widths and removal')
} finally {
  if(browser)await browser.close()
  await new Promise(r=>server.httpServer.close(r))
}
