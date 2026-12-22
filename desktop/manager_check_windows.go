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
  if(i===3){
   const load=[...document.querySelectorAll('button')].find(b=>b.textContent.includes('试玩'))
   load.click()
   for(let j=0;j<20&&!document.querySelector('.gameGrid');j++)await pause()
   const step=document.querySelector('.gameGrid button')
   if(!step)throw Error('无法加载 IGP1 · '+(document.querySelector('.msg')?.textContent||''))
   step.click();await pause()
   if(!document.querySelector('.playArea').textContent.includes('1 步'))throw Error('落子失败')
  }
 }
 if(document.querySelectorAll('nav a').length!==8)throw Error('菜单数量有误')
 x.dataset.test='pass'
})().catch(e=>x.dataset.test='fail '+e)
})()`
