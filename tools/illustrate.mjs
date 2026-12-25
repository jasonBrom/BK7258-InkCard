// Render the documentation from the same WebGL model and firmware frames as the console.
// From web/ after npm ci, set PLAYWRIGHT and TEST_BROWSER if needed, then
// node ../tools/illustrate.mjs. No device, live sensor data or web fonts are used.
import {createRequire} from 'node:module'
import {fileURLToPath} from 'node:url'
import {readFileSync} from 'node:fs'
import {resolve} from 'node:path'
import {createServer} from '../web/node_modules/vite/dist/node/index.js'

const root=fileURLToPath(new URL('../',import.meta.url))
const web=resolve(root,'web')
const out=resolve(root,'docs/assets')
const {chromium}=createRequire(resolve(web,'package.json'))(process.env.PLAYWRIGHT||'playwright')
const server=await createServer({root:web,configFile:false,server:{host:'127.0.0.1',port:5425,strictPort:true,hmr:false}})
const frame=f=>'data:image/png;base64,'+readFileSync(resolve(out,'screens',f+'.png')).toString('base64')
const style=String.raw`
*{box-sizing:border-box}
:root{--ink:#17191d;--signal:#fff100;--paper:#eceef1}
body{margin:0;color:var(--ink);background:var(--paper);font:32px "MiSans","Microsoft YaHei","Noto Sans CJK SC",sans-serif;overflow:hidden}
img{display:block}
#cover{height:100%;background:radial-gradient(ellipse at 87% 91%,#343941 2%,#25282d 40%,#15171b 85%);color:white}
.mono{font:600 21px "Consolas","Liberation Mono",monospace;letter-spacing:2.4px}
.crest{display:flex;align-items:center;gap:18px;font-size:37px;letter-spacing:4px;font-weight:700;position:absolute;top:68px;left:83px}
.crest img{width:63px;height:63px}
.crest span{font:600 19px monospace;letter-spacing:2px;margin-left:8px;color:#afbac6}
.machine{position:absolute;filter:drop-shadow(18px 31px 24px #0008)}
canvas{width:100%;height:100%}
.word{font:700 158px/1.05 "Arial",sans-serif;letter-spacing:-9px;position:absolute;left:73px;top:226px}
.desc{font-weight:600;letter-spacing:5px;font-size:46px;position:absolute;left:86px;top:423px}
.note{position:absolute;top:523px;left:87px;font-size:22px;color:var(--signal);letter-spacing:1.5px}
.rail{position:absolute;bottom:62px;left:88px;width:522px;display:flex;align-items:center;gap:18px;color:#c8cdd5;font-size:18px}
.rail span{display:block;width:85px;height:16px;background:repeating-linear-gradient(115deg,#fff100 0 6px,transparent 6px 10px)}
.suffix{position:absolute;bottom:63px;right:76px;color:#bdc7d0;font-size:17px;letter-spacing:1px}
.band{position:absolute;top:0;bottom:0;left:1040px;width:246px;transform:skewX(-22deg);background:var(--signal)}
.fig{display:flex;align-items:center;gap:22px;font-size:38px;font-weight:700;line-height:1}
.fig::before{content:"";display:block;height:36px;width:12px;background:repeating-linear-gradient(-45deg,var(--signal) 0 6px,var(--ink) 6px 10px)}
.fig small{margin-left:auto;font:600 20px monospace;letter-spacing:2px;color:#545b65}
section{padding:54px 58px}
.frames{display:flex;gap:29px;align-items:start;margin-top:45px}
.frames article{flex:1}
.frames article img{width:100%;background:white;border:1px solid #aab0b8}
.frames article b{font-size:24px;display:flex;align-items:center;gap:14px;margin-top:24px}
.frames code{background:var(--ink);color:var(--signal);padding:6px 11px;font:600 20px monospace;clip-path:polygon(0 0,100% 0,100% 77%,82% 100%,0 100%)}
.dot{background-image:radial-gradient(#b8bcc4 1.1px,transparent 1.1px);background-size:24px 24px}
`
function topo(){
  let lines=''
  for(let n=0;n<56;n++){
    let d=''
    for(let i=0;i<=240;i++){
      const t=i*Math.PI/120,a=105+12*n
      const r=a*(1+.065*Math.sin(3*t+.01*n)+.044*Math.sin(6*t+.03*n)+.013*Math.cos(11*t+.4))
      d+=(i?'L':'M')+Math.round(1055+Math.cos(t)*r*1.33)+' '+Math.round(66+Math.sin(t)*r)
    }
    lines+='<path d="'+d+'Z" stroke="#e3e6ec" stroke-width="'+(n%6?1:2.5)+'" fill="none"/>'
  }
  return '<svg style="position:absolute;opacity:.12;top:0;left:0" width="100%" height="100%">'+lines+'</svg>'
}
function strip(title,code,items){
  return '<section><div class="fig">'+title+'<small>'+code+'</small></div><div class="frames">'+
    items.map(([f,t],i)=>'<article><img src="'+frame(f)+'"><b><code>0'+(i+1)+'</code>'+t+'</b></article>').join('')+
    '</div></section>'
}
function pcb(){
  const jpg=readFileSync(resolve(out,'inkcard-pcb1.jpg')).toString('base64')
  // Orthographic rear view of PCB1. Locations on the 836-pixel board illustration below.
  const pins=[
    ['USB-C','USBC1  /  CH343P',469,302],
    ['屏幕排线','24 PIN  /  0.5 mm',792,391],
    ['三向拨轮','SW3  /  SLLB510100',445,539],
    ['主控模组','U1  /  BK7258',793,696],
    ['电池焊盘','J1  /  BAT',517,794],
    ['电源开关','SW2  /  POWER',1122,276],
    ['NFC 天线座','JP1  /  U.FL',1011,328],
    ['麦克风','MIC1  /  MIC',1098,490],
    ['环境传感器','U7  /  BME690',1091,574],
    ['TF 卡座','CARD1  /  SDIO',1055,732]
  ]
  const labels=pins.map(([label,part,x,y],i)=>{
    const right=i>=5,line=229+141*(i%5),a=right?1278:302,b=right?1238:342
    const text=right?1516:64,anchor=right?'end':'start'
    const path='M'+a+' '+line+' H'+b+' L'+(b+(right?-1:1)*Math.abs(line-y))+' '+y+' H'+x
    return '<g text-anchor="'+anchor+'"><text font-size="34" font-weight="700" x="'+text+'" y="'+(line-7)+'">'+label+'</text>'+
      '<text font-family="monospace" font-size="23" fill="#555d66" x="'+text+'" y="'+(line+30)+'">'+part+'</text></g>'+
      '<path d="'+path+'" fill="none" stroke="white" stroke-width="6"/><path d="'+path+'" fill="none" stroke="#181b20" stroke-width="3"/>'+
      '<circle cx="'+x+'" cy="'+y+'" r="11" fill="#fff100" stroke="#121417" stroke-width="4"/>'
  }).join('')
  return '<section><div class="fig">主板元件面<small>PCB1  /  从背面看，挂绳孔朝上</small></div></section>'+
    '<img style="position:absolute;top:114px;left:372px;width:836px" src="data:image/jpeg;base64,'+jpg+'">'+
    '<svg style="position:absolute;inset:0" width="1580" height="940" fill="#17191d">'+labels+'</svg>'
}
function architecture(){
  const col=data=>'<div class="nodes">'+data.map(([tag,name,t])=>
    '<article><small>'+tag+'</small><b>'+name+'</b><span>'+t+'</span></article>').join('')+'</div>'
  const wires='<div class="wires"><i></i><i></i><i></i></div>'
  return '<section><div class="fig">从传感器到屏幕<small>04  /  SIGNAL PATH</small></div>'+
    '<style>.map{display:grid;grid-template-columns:438px 100px 388px 100px 438px;align-items:center;margin-top:56px}'+
    '.nodes{display:grid;gap:24px}.nodes article{height:167px;display:flex;flex-direction:column;justify-content:center;background:white;padding:0 29px;border-left:6px solid var(--ink)}'+
    '.map small{font:600 19px monospace;letter-spacing:2px;color:#545b65}.nodes b{font-size:32px;margin:8px 0 5px}.nodes span{font-size:23px;color:#454b54}'+
    '.chip{height:443px;background:var(--ink);clip-path:polygon(0 0,100% 0,100% 92%,91% 100%,0 100%);color:white;display:flex;flex-direction:column;justify-content:center;padding:0 35px}'+
    '.chip h2{font:700 65px Arial;letter-spacing:-2px;margin:9px 0 30px}.chip small{color:var(--signal);font-size:19px}.chip b{font-size:27px}.chip em{display:block;color:#c7cad1;font-size:21px;font-style:normal;margin:6px 0 25px}.chip p{margin:0;border-top:2px solid #5a616b;padding-top:25px;font:19px monospace}'+
    '.wires{position:relative;display:flex;flex-direction:column;gap:187px}.wires i{background:var(--ink);height:4px;width:100%;position:relative}.wires i:before{content:"";width:13px;height:13px;background:var(--signal);border:3px solid var(--ink);position:absolute;top:-8px;left:40px;transform:rotate(45deg)}'+
    '</style><div class="map">'+col([
      ['01   ·   I²C','BME690','温湿度、气压与十步气阻'],
      ['02   ·   I²C','QMI8658B','静止判断与高度变化参考'],
      ['03   ·   INPUT','拨杆、供电和音频','三向操作、充电状态、拾音']
    ])+wires+'<aside class="chip"><small>INKCARD  /  PCB1</small><h2>BK7258</h2>'+
    '<b>双核主控</b><em>采样、推理、排版、连接</em><b>480 × 800</b><em>一帧黑白图占 48,000 字节</em>'+
    '<p>8 MiB Flash · 16 MiB PSRAM</p></aside>'+wires+col([
      ['04   ·   SPI','EPD0426A02','墨水屏全刷和差分刷新'],
      ['05   ·   SDIO','TF 存储','照片、书、游戏、模型和采集记录'],
      ['06   ·   LINK','USB / BLE / Wi-Fi','本地管理、NFC 和 Wi-Fi 上报']
    ])+'</div></section>'
}
let browser
try{
  await server.listen()
  browser=await chromium.launch({headless:true,executablePath:process.env.TEST_BROWSER||undefined,args:['--enable-unsafe-swiftshader']})
  const p=await browser.newPage({locale:'zh-CN',deviceScaleFactor:1})
  const errors=[]
  p.on('pageerror',e=>errors.push(e.message))
  await p.route('**/figure',r=>r.fulfill({contentType:'text/html; charset=utf-8',body:'<!DOCTYPE html><html lang="zh"><meta charset="utf-8"><style>'+style+'</style><body></body></html>'}))
  async function save(file,w,h,html,models=[]){
    if(process.argv.length>2&&!process.argv.slice(2).includes(file))return
    await p.setViewportSize({width:w,height:h})
    await p.goto('http://127.0.0.1:5425/figure')
    await p.evaluate(async ({html,models})=>{
      document.body.style.height='100vh'
      document.body.innerHTML=html
      await document.fonts.ready
      await Promise.all(Array.from(document.images,img=>img.decode()))
      const shots=document.querySelectorAll('.frames article img')
      if(shots.length){
        // Reuse the manager's coverage filter when the 480 x 800 screen
        // is too small to reproduce each individual ink dot.
        const {drawBits}=await import('/src/media.ts')
        for(const photo of shots){
          const c=document.createElement('canvas')
          c.width=480;c.height=800
          const ctx=c.getContext('2d')
          ctx.drawImage(photo,0,0)
          const buf=ctx.getImageData(0,0,480,800).data,packed=new Uint8Array(48000)
          for(let i=0;i<480*800;i++)if(buf[4*i]>=128)packed[i>>3]|=128>>(i&7)
          drawBits(c,packed,480,800,photo.clientWidth,photo.clientHeight)
          photo.src=c.toDataURL()
          await photo.decode()
        }
      }
      if(models.length){
        const {chassis}=await import('/src/chassis.ts')
        for(const [id,src,params] of models){
          const image=new Image();image.src=src;await image.decode()
          const vm=await chassis(document.querySelector('#'+id),new AbortController().signal)
          if(id==='back')vm.ivory(true)
          vm.update(image)
          vm.rotate(...params)
        }
      }
      await new Promise(done=>requestAnimationFrame(()=>requestAnimationFrame(()=>done())))
      for(const item of document.querySelectorAll('.frames b,.fig,.word,.desc,.note')){
        if(item.getBoundingClientRect().bottom>innerHeight-8)throw new Error('caption outside frame')
      }
    },{html,models})
    if(errors.length)throw new Error(errors.join(', '))
    await p.screenshot({path:resolve(out,file+'.png'),animations:'disabled'})
    console.log(file,w,h)
  }
  await save('pcb1',1580,940,pcb())
  await save('emoji',1580,790,strip('小智的表情','10  /  VOICE',[
    ['03voice','等待唤醒'],['chat_listen','正在听'],['wake_start','连接中'],['10offline','网络已断开']]))
  await save('architecture',1580,778,architecture())
  const mark='<img alt="" src="/mark.svg">'
  await save('inkcard',1660,798,'<main id="cover">'+topo()+
    '<div class="band"></div><div class="crest">'+mark+'山岚 <span> / &nbsp; BK7258</span></div>'+
    '<div class="word">InkCard</div><div class="desc">墨水屏环境卡片</div>'+
    '<div class="note mono">BME690 &nbsp; / &nbsp; 4.26″ E-PAPER &nbsp; / &nbsp; 480 × 800</div>'+
    '<div class="rail mono"><span></span> USB &nbsp;·&nbsp; BLE &nbsp;·&nbsp; WI-FI &nbsp;·&nbsp; NFC</div>'+
    '<div class="machine" style="top:-4px;left:1086px;width:548px;height:721px" id="back"></div>'+
    '<div class="machine" style="top:37px;left:646px;width:582px;height:737px" id="front"></div>'+
    '<div class="suffix mono">ID62R &nbsp; / &nbsp; PA12</div></main>',
    [['back',frame('02photo'),[.02,-.42,-.13]],['front',frame('air_ready'),[-.065,.48,.105]]])
  await save('reader',1580,790,strip('从选书到续读','05  /  READER',[
    ['lighthouse_list','按原比例浏览'],['lighthouse','打开书封'],['lighthouse_first','开始阅读'],['lighthouse_end','读到末页']]))
  await save('frame',1580,790,strip('同一张照片，四种画幅','06  /  FRAME',[
    ['08album','满屏'],['frame_matte','留白'],['frame_print','题签'],['frame_reverse','负片']]))
  await save('tones',1580,790,strip('同一张照片，四种黑白效果','07  /  PRINT',[
    ['tone_diffuse','细腻扩散'],['tone_bayer','有序网点'],['tone_atkinson','柔和颗粒'],['tone_ink','黑白线稿']]))
  await save('navigation',1580,790,strip('从开机到控制中心','01  /  NAVIGATION',[
    ['boot_right','开机标志'],['air_ready','空气首页'],['hub_functions','控制中心'],['directory','功能目录']]))
  await save('voice-center',1580,790,strip('小智和控制中心','09  /  VOICE  +  CONTROLS',[
    ['03voice','唤醒词'],['wake_button','按键唤醒'],['hub_functions','常用功能'],['hub_settings','设备设置']]))
  await save('features',1580,790,strip('卡片上的日常工具','02  /  FIELD TOOLS',[
    ['alt_calibrated','海拔计'],['gallery_relay','我的相框'],['game_play','安装游戏后'],['home_assistant','Home Assistant']]))
  await save('connect',1580,790,strip('把卡片连到手机或电脑','04  /  PAIRING',[
    ['hub_settings','控制中心选设置'],['settings','进入连接设备'],['link','打开蓝牙配对'],['tag_connect','可选的 NFC 入口']]))
  await save('settings',1580,790,strip('屏幕和拨轮分开设置','08  /  PREFERENCES',[
    ['refresh_options','显示设置'],['guide','按键设置'],['purge_confirm','深度清屏确认'],['ha_wifi','Wi-Fi 上报']]))
  await save('sample',1580,790,strip('从采样到识别','03  /  GAS SENSOR',[
    ['05nose','功能中选气体识别'],['hp_collect','电脑直采'],['hp_saved','核对有效周期'],['hp_card','模型结果示例']]))
}finally{
  await browser?.close()
  await server.close()
}
