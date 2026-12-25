//go:build windows && amd64

package main

// Disabled during ordinary use. This exercises embedded WebView resources
// without opening COM ports, radios or the owner's Lab workspace.
const managerCheck = `(()=>{
const x=document.documentElement
if(!document.querySelector('main h1')||x.dataset.test)return
x.dataset.test="checking"
;(async()=>{
 const pause=()=>new Promise(r=>setTimeout(r,160))
 const names=['设备总览','相框','电子书','游戏模块','气体实验室','NFC 标签','设备设置','固件升级']
 if((await window.mygo.call('Bridge.Current'))!=='null')throw Error('Bridge.Current')
 // Exercise an actual 256 KiB WebView → Go message without any device.
 if(await window.mygo.call('Bridge.FileProgress',1)!==-1)throw Error('Bridge.FileProgress')
 let offline=false
 try{
  await window.mygo.call('Bridge.FileWindow',1,'42050a00'+'00'.repeat(16),btoa('a'.repeat(262144)))
 }catch(e){offline=String(e?.message||e).includes('请先连接卡片')}
 if(!offline)throw Error('快传分块未到达本机连接检查')
 const marker='ink.test.storage'
 try{
  localStorage.setItem(marker,'ready')
  if(localStorage.getItem(marker)!=='ready')throw Error('WebView 无法记录本机偏好')
 }finally{localStorage.removeItem(marker)}
 if(!document.querySelector('.modelFrame'))throw Error('缺少模型')
 for(const [i,el] of [...document.querySelectorAll('nav a')].entries()){
  el.click()
  await pause()
  if(document.querySelector('h1')?.textContent!==names[i])throw Error('未进入 '+names[i])
  if(i===6){
   const open=[...document.querySelectorAll('button')].find(b=>b.textContent==='测量旧字残影')
   if(!open)throw Error('缺少测量入口')
   open.click();await pause()
   const frame=document.querySelector('dialog[open] iframe.badgeMeter')
   if(!frame||frame.getAttribute('sandbox')!=='allow-scripts')throw Error('缺少隔离测量页')
   const html=await (await fetch(frame.src)).text()
   if(!html.includes('定位等级标签')||!html.includes("connect-src 'none'"))throw Error('测量资源不完整')
   document.querySelector('dialog[open] [aria-label="关闭"]').click();await pause()
   if(document.querySelector('iframe.badgeMeter'))throw Error('测量结束后窗口未清除')
  }
  if(i===3){
   const load=[...document.querySelectorAll('button')].find(b=>b.textContent.includes('熄灯时刻'))
   load.click()
   for(let j=0;j<20&&!document.querySelector('.gameGrid');j++)await pause()
   const step=document.querySelector('.gameGrid button')
   if(!step)throw Error('无法加载 IGP1 · '+(document.querySelector('.msg')?.textContent||''))
   step.click();await pause()
   if(!document.querySelector('.playArea').textContent.includes('1 步'))throw Error('落子失败')
   const byText=name=>[...document.querySelectorAll('button')].find(b=>b.textContent.includes(name))
   byText('叠峰 1024').click()
   for(let j=0;j<20&&!document.querySelector('.ridgeGrid');j++)await pause()
   if(!document.querySelector('.ridgeGrid'))throw Error('无法加载 IGP2')
   byText('3 步挑战').click();await pause()
   for(const dir of ['向左','向上','向上']){
    document.querySelector('.ridgePad button[aria-label="'+dir+'"]').click();await pause()
   }
   if(!document.querySelector('.ridgeInfo').textContent.includes('1792 分'))throw Error('1024 挑战未完成')
  }
 }
 if(document.querySelectorAll('nav a').length!==8)throw Error('菜单数量有误')
 x.dataset.test='pass'
})().catch(e=>x.dataset.test='fail '+e)
})()`
