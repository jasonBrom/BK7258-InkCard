// Optional end-to-end test. Build the production console first. The server
// only serves dist/, on loopback. This test never opens a hardware chooser.
import {preview} from 'vite'
import {createRequire} from 'node:module'
import {readFileSync} from 'node:fs'
import assert from 'node:assert/strict'
const {chromium}=createRequire(import.meta.url)(process.env.PLAYWRIGHT||'playwright')
const server=await preview({preview:{host:'127.0.0.1',port:45293,strictPort:true}})
let browser
try{
  browser=await chromium.launch({headless:true,executablePath:process.env.TEST_BROWSER||undefined,args:['--enable-unsafe-swiftshader']})
  const p=await browser.newPage({locale:'zh-CN',viewport:{width:1380,height:960}})
  p.setDefaultTimeout(8500)
  const errors=[]
  p.on('pageerror',e=>errors.push(e.message))
  p.on('requestfailed',r=>{if(r.failure()?.errorText!=='net::ERR_ABORTED')errors.push(r.url())})
  const button=(name,scope=p)=>scope.getByRole('button',{name,exact:true})
  const navigate=async key=>{await p.locator('nav a[href="#'+key+'"]').click();await p.waitForURL('**/#'+key)}
  const confirm=async name=>button(name,p.locator('dialog[open]')).click()
  const shot=async name=>{
    if(!process.env.SCREEN_DIR)return
    await p.locator('.msg[role=status]').waitFor({state:'hidden',timeout:13000})
    await p.screenshot({path:process.env.SCREEN_DIR+'/'+name+'.png',animations:'disabled',fullPage:true})
  }
  const pick=(index,file)=>p.locator('input[type=file]').nth(index).setInputFiles(file)
  await p.goto('http://127.0.0.1:45293/',{waitUntil:'networkidle'})
  await p.locator('.sensors').waitFor()
  await p.waitForTimeout(500)
  await shot('console')
  await button('相框').click()
  await p.locator('.modelBlock .dashCap').getByText('我的相框').waitFor()
  await button('空气').click()
  await p.locator('.sensors button').first().click()
  assert.equal(await p.getByLabel('趋势指标').inputValue(),'temperature')
  await p.getByLabel('曲线时间').selectOption('900')
  const file=p.waitForEvent('download');await button('导出').click();assert.match((await file).suggestedFilename(),/^inkcard-demo-.*\.csv$/)
  await button('连接设备').click()
  await p.locator('dialog button').getByText('Wi-Fi').click()
  await p.locator('dialog').getByText(/普通网页/).waitFor()
  await button('返回').click()
  await navigate('gallery')
  await pick(0,{buffer:readFileSync('../docs/assets/screens/08album.png'),mimeType:'image/png',name:'雪线.png'})
  await p.locator('canvas.art').waitFor()
  await p.getByLabel('适配方式').selectOption('fill')
  await p.getByLabel('黑白转换').selectOption('solid')
  await p.getByLabel('目标槽位').selectOption('17')
  await button('预览写入').click()
  await confirm('预览写入')
  await button('导出 IMG017.BIN').waitFor()
  await p.locator('.work').waitFor({state:'hidden'})
  await p.waitForTimeout(180)
  await shot('gallery')
  await button('移除 IMG017.BIN').click();await confirm('取消')
  await button('导出 IMG017.BIN').waitFor()
  await button('移除 IMG017.BIN').click();await confirm('确认移除')
  await p.getByText('还没有写入相片。',{exact:false}).waitFor()
  await navigate('reader')
  await button('原书与书架').waitFor()
  for(const name of ['山海札记.md','雾中的灯塔.txt']){
    await pick(0,{name,mimeType:'text/plain',buffer:Buffer.from('# 第一章 山雾\n清晨的灯塔。')})
    await button('添加到预览').click()
    await confirm('预览写入')
    await button(name.endsWith('.md')?'导出 ICB00.MD':'导出 ICB00.TXT').waitFor()
    await p.locator('.work').waitFor({state:'hidden'})
  }
  await shot('shelf')
  const copy=p.waitForEvent('download')
  await button('导出 ICB00.MD').click()
  assert.equal((await copy).suggestedFilename(),'ICB00.MD')
  await button('移除 ICB00.MD').click();await confirm('确认移除')
  await button('导出 ICB00.MD').waitFor({state:'detached'})
  await button('TXT 自定义书封').click()
  await pick(0,{name:'山间札记.txt',mimeType:'text/plain',buffer:Buffer.from('山间札记\n沿着山脊走了两公里。')})
  await p.getByText('山间札记',{exact:true}).waitFor()
  await pick(1,{buffer:readFileSync('../docs/assets/screens/08album.png'),mimeType:'image/png',name:'雪线.png'})
  await p.locator('canvas.art').waitFor()
  const dims=await p.locator('canvas.art').evaluate(c=>[c.width,c.height])
  assert.deepEqual(dims,[240,400])
  await button('预览写入').click();await confirm('预览写入')
  await button('导出 BOOK.ICV').waitFor()
  await navigate('games')
  await button('试玩「熄灯时刻」').click()
  await p.locator('.gameGrid button').first().click()
  await p.getByText('1 步',{exact:true}).waitFor()
  await button('预览安装').click();await confirm('预览写入')
  await button('导出 G00.IGP').waitFor()
  await shot('game')
  await navigate('nfc')
  await button('清空输入').click()
  await p.locator('input[maxlength]').fill('abc\n123')
  await p.locator('input[maxlength]').fill('http://bad.invalid')
  assert.equal(await button('预览写入').isDisabled(),true)
  await button('一碰连接').click()
  await button('预览写入').click();await confirm('预览写入')
  await button('导出 NFC.TXT').waitFor()
  await navigate('gas')
  await p.getByLabel('加热曲线').selectOption('3')
  await p.getByLabel(/重复次数/).fill('2')
  await p.locator('.soft').getByText('120 分钟').waitFor()
  await button('连接设备后采集').click()
  await confirm('返回')
  await navigate('settings')
  await button('恢复偏好设置').click();await confirm('取消')
  await navigate('upgrade')
  await p.getByText('升级包检查',{exact:true}).waitFor()
  for(const width of [1366,1110,940,810,620,412,360,320]){
    await p.setViewportSize({width,height:856})
    for(const key of ['overview','gallery','reader','games','gas','nfc','settings','upgrade']){
      await p.evaluate(key=>location.hash=key,key)
      await p.locator('nav a[aria-current][href="#'+key+'"]').waitFor({state:'attached'})
      await p.waitForTimeout(85)
      const overflow=await p.evaluate(()=>document.documentElement.scrollWidth-window.innerWidth)
      assert.ok(overflow<2,key+' at '+width+' overflow '+overflow)
      if(width===412&&key==='overview')await shot('mobile-web')
    }
  }
  // Exercise the Windows dialog against a local bridge fixture. No radio,
  // serial access, real controller identity or actual network switch.
  await p.setViewportSize({width:940,height:660})
  await p.addInitScript(()=>{
    const lan='10.101.3.20',ap='192.168.58.1'
    let target=''
    if(!localStorage.getItem('ink.last')){
      localStorage.setItem('ink.last',JSON.stringify({slot:4,method:'wifi',target:lan}))
    }
    window.mygo={async call(name,arg){
      if(name==='Bridge.Current')return 'null'
      if(name==='Bridge.Ports')return '[]'
      if(name==='Bridge.Disconnect'||name==='Bridge.Pairing')return ''
      if(name==='Bridge.Connect'){
        const conf=JSON.parse(arg)
        target=conf.target
        return JSON.stringify({method:conf.method,slot:conf.slot,target})
      }
      if(name==='Bridge.Frame'){
        if(target!==lan&&target!==ap)throw Error('模拟握手中断')
        const frame=new Uint8Array(192)
        frame.set([68,0,0,1,2,0,4,0])
        new DataView(frame.buffer).setUint32(16,target===ap?8192:256,true)
        frame.set(new TextEncoder().encode(target),80)
        return Array.from(frame,x=>x.toString(16).padStart(2,'0')).join('')
      }
      throw Error('Unrecognized method '+name)
    }}
  })
  await p.goto('http://127.0.0.1:45293/',{waitUntil:'networkidle'})
  await button('连接设备').click()
  const ip=p.getByLabel('卡片 IP')
  assert.equal(await ip.inputValue(),'10.101.3.20')
  await button('填入直连地址').click()
  assert.equal(await ip.inputValue(),'192.168.58.1')
  await button('上次局域网').click()
  assert.equal(await ip.inputValue(),'10.101.3.20')
  await ip.fill('10.22.33.44')
  await confirm('连接设备')
  await p.getByText('模拟握手中断',{exact:false}).waitFor()
  await confirm('返回')
  await button('连接设备').click()
  assert.equal(await ip.inputValue(),'10.101.3.20')
  await button('填入直连地址').click()
  await confirm('连接设备')
  await button('管理连接').click()
  await confirm('断开连接')
  await p.reload({waitUntil:'networkidle'})
  await button('连接设备').click()
  assert.equal(await ip.inputValue(),'10.101.3.20')
  assert.equal(await p.getByLabel('授权方式').inputValue(),'4')
  await confirm('连接设备')
  await button('管理连接').waitFor()
  console.log('PASS desktop dialog / AP switch, failed handshake, saved LAN and original slot on reload')
  assert.deepEqual(errors,[])
  console.log('PASS console / 64 layouts / demo actions, offline TF, book aspect, game, NFC, task and reset guards')
} finally{
  if(browser)await browser.close()
  await new Promise(r=>server.httpServer.close(r))
}
