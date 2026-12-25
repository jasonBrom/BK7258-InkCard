import {useEffect,useRef,useState} from 'react'
import {ArrowRight,Bluetooth,CheckCircle,Download,FileCheck2,FolderOpen,LoaderCircle,Nfc,RotateCw,Upload,Wifi} from 'lucide-react'
import {Box,Row,Choose,HomeCheck,InfoLink,Popup} from './ui'
import {useCard,errorText} from './session'
import {encoder,decoder,check,crc32,fileName,u32,version,parseIdle} from './protocol'
import {humanSize,validate} from './media'
import {power} from './data'
import {useStorage,occupied} from './storage'
import {appJSON,invoke,save,Package} from './desktop'
import {png} from './panel'
import {PanelOptions,Feedback} from './DisplayOptions'
import {HomePush} from './HomePush'

function Switch({label,on,flip,disabled=false}:{label:string,on:boolean,flip:()=>void,disabled?:boolean}){
  return <label className="switchLine"><span>{label}</span><input type="checkbox" className="toggle" disabled={disabled} checked={on} onChange={flip}/></label>
}
const trimNames=['USB 温度 / °C','电池温度 / °C','相对湿度 / %','气压 / hPa']
const limits=[10,10,20,15]
function elapsed(ms:number){
  const sec=Math.floor(ms/1000)
  if(ms<60000)return (ms/1000).toFixed(1)+' 秒'
  if(sec<3600)return Math.floor(sec/60)+' 分 '+sec%60+' 秒'
  return Math.floor(sec/3600)+' 小时 '+Math.floor(sec/60)%60+' 分'
}

function BatteryPeriod({stats}:{stats:ReturnType<typeof parseIdle>}){
  if(!stats.hasPeriodStats)return null
  const p=stats.period
  if(!p)return <p>本次开机还没有电池记录。电池供电至少 2 秒，接回 USB 后可读取上次记录。</p>
  const labels=['常规刷新','节能刷新','环境稳定','跟随变化','低电量节能','其他页面','暂停监测']
  return <section className="batteryPeriod" aria-label="电池供电记录">
    <header><span>{p.ongoing?'本次':'上次'}电池供电</span><strong>{elapsed(p.total)}</strong></header>
    {p.levels.map((ms,i)=>ms>0?<div key={i} className="batteryLevel">
      <span>{labels[i]}</span><i aria-hidden="true"><b style={{width:ms/p.total*100+'%'}}/></i>
      <span>{elapsed(ms)}</span></div>:null)}
    <Row name="屏幕刷新">{p.activations} 次</Row>
    <Row name="屏幕驱动用时">{elapsed(p.drive)}</Row>
    <Row name="请求联网">{elapsed(p.requested)}</Row>
    {!stats.wake&&<Row name="允许休眠的等待">{elapsed(p.permitted)}</Row>}
    <p>以上用时会重叠。接回 USB 后保留最近一段，重启清零。</p>
  </section>
}

function SamplingStats({stats}:{stats:ReturnType<typeof parseIdle>}){
  const w=stats.wake
  if(!w)return <>
    <Row name="开机以来允许休眠的等待">{(stats.seconds/60).toFixed(1)} 分钟</Row>
    <Row name="单次最长等待">{(stats.longest/1000).toFixed(2)} 秒</Row>
    <Row name="申请成功 / 中止">{stats.votes} / {stats.skipped} 次</Row>
    <Row name="定时器回调">{stats.alarms} 次</Row>
    <p>统计主循环在允许休眠时的等待时间。无线模块可能仍在运行，实际耗电量需要另测。</p>
  </>
  return <section className="batteryPeriod" aria-label="采样和按键">
    <header>本次开机 · 所有电池时段</header>
    <Row name="空气采样">{w.batterySamples} 次</Row>
    <Row name="采样时序告警">{w.batterySamples?w.batteryWarnings+' 次':'—'}</Row>
    <Row name="最大延迟">{w.batterySamples?w.batteryMaxLate+' ms':'—'}</Row>
    <Row name="拨轮和中键">{w.batteryActions} 次</Row>
    <details>
      <summary>查看含 USB 的开机总计</summary>
      <Row name="空气采样">{w.samples} 次</Row>
      <Row name="采样时序告警">{w.samples?w.warnings+' 次':'—'}</Row>
      <Row name="最大延迟">{w.samples?w.maxLate+' ms':'—'}</Row>
      <Row name="拨轮和中键">{w.actions} 次</Row>
      <Row name="按键中断">{w.keyIrqs} 次</Row>
      <Row name="轮询捕获电平变化">{w.levelEdges} 次</Row>
      <Row name="USB 电平中断">{w.usbIrqs} 次</Row>
    </details>
    <p>断开 USB 后正常使用，再接回读取。采样统计跳过启动和暂停恢复的首轮。按键计数只含卡片接受的操作。</p>
  </section>
}

export function Preferences(){
  const {a,busy,consent,confirm,previewing,dev,issue,run}=useCard()
  const [counters,setCounters]=useState<{device:typeof dev,up:number,values:ReturnType<typeof parseIdle>}>()
  const stats=counters?.device===dev&&counters.up<=a.uptime?counters.values:undefined
  const [pressure,change]=useState<string>(),[adjust,trim]=useState<string[]>()
  const [showMeter,setMeter]=useState(false)
  const voice=a.voice
  const voiceChange=(value:number)=>{if(value!==voice)void consent(1,[value])}
  useEffect(()=>{if(a.confirm===2){trim(undefined);change(undefined)}},[a.confirm])
  const baro=pressure??((a.reference===2?a.qnh:101325)/100).toFixed(2)
  const values=adjust??a.trim.map(v=>(v/100).toFixed(2))
  const disabled=!!busy||(!previewing&&(a.confirm===1||a.running||!!a.page||!!a.view))
  const reset=(k:number,title:string,msg:string)=>confirm(title,msg+' TF 文件和模型保留。请在卡片上确认。',()=>consent(k),'继续',true)
  return <>
    <HomeCheck title="修改设置前，请先回到空气主页"/>
    <Feedback/>
    <div className="split balance">
      <div className="stack">
        {a.panelSettings&&<PanelOptions/>}
        <Box heading="小智设置" kicker="VOICE">
          <div className="options">{['语音唤醒','唤醒提示音','连续对话','语音播报'].map((label,i)=>
            <Switch key={i} label={label} disabled={disabled} on={!(voice&(1<<i))} flip={()=>voiceChange(voice^(1<<i))}/>)}</div>
          <label>允许读取<select className="select" disabled={disabled} value={voice&48} onChange={e=>voiceChange(voice&15|Number(e.target.value))}>
            <option value={32}>不共享</option><option value={0}>温湿度与 IAQ</option><option value={16}>环境与气体识别结果</option>
          </select></label>
        </Box>
        <HomePush locked={disabled}/>
        {a.inkBeacon&&<Box heading="电池与续航" kicker="POWER">
          <Row name="电池模式">{['节能监测','持续联网','长时阅读'][a.powerMode]??'未知'}</Row>
          <Row name="当前状态">{a.usb?'USB 供电':a.paperIdle?'暂停监测与记录':['常规运行','节能刷新','环境稳定','跟随读数变化','低电量节能'][a.pace]??'未知'}</Row>
          {!previewing&&<button className="btn" disabled={!!busy} onClick={()=>run('读取本次开机统计',async()=>{
            setCounters({device:dev,up:a.uptime,values:await dev.idleStats()})
          },{refresh:false})}>读取本次开机统计</button>}
          {stats&&<>
            <BatteryPeriod stats={stats}/>
            <SamplingStats stats={stats}/>
          </>}
        </Box>}
        <Box heading="设备信息">
          <Row name="固件版本">{a.firmware} / DISPLAY</Row>
          <Row name="卡片 Wi-Fi">{previewing?'预览':issue?'状态未知':a.online?'已连接':'离线'}</Row>
          {!previewing&&a.online&&!issue&&<>
            <Row name="局域网地址">{a.ip||'等待服务就绪'}</Row>
          </>}
          <Row name="电源">{power(a)}</Row>
          <Row name="本次运行">{Math.floor(a.uptime/3600000)} 时 {Math.floor(a.uptime/60000)%60} 分</Row>
        </Box>
      </div>
      <div className="stack">
        <Box heading="海拔基准" kicker="ALTIMETER">
          {a.checkHeight&&<div className="soft">上次校准需要复核。可在卡片的海拔计页面用已知高度重新校准。</div>}
          <Row name="当前基准">{a.reference===1?'本地校准 · '+a.localHeight.toFixed(1)+' m':a.reference===2?(a.qnh/100).toFixed(2)+' hPa':'标准气压'}</Row>
          <label>海平面气压 / hPa<input type="number" step=".01" min="800" max="1100" className="input" value={baro} onChange={e=>change(e.target.value)}/></label>
          <div className="actions">
            <button className="btn" disabled={disabled||a.reference===0} onClick={()=>consent(3,[0])}>恢复标准气压</button>
            <button className="btn btn-primary" disabled={disabled||!(+baro>=800&&+baro<=1100)} onClick={()=>consent(3,[Math.round(+baro*100)])}>更新基准</button>
          </div>
        </Box>
        <Box heading="读数修正" kicker="OFFSET">
          <p>在环境稳定后，用参考仪表读数减去卡片读数。温度按 USB 和电池供电分别设置。</p>
          <div className="formGrid">{trimNames.map((text,i)=><label key={i}>{text}
            <input className="input" type="number" min={-limits[i]} max={limits[i]} value={values[i]} step=".01" onChange={e=>trim(values.map((x,k)=>i===k?e.target.value:x))}/></label>)}</div>
          <small className="quiet">温度 ±10 °C · 湿度 ±20% RH · 气压 ±15 hPa</small>
          <div className="actions"><button className="btn" onClick={()=>trim(undefined)} disabled={!adjust}>还原</button>
            <button className="btn btn-primary" disabled={disabled||!adjust||values.some((v,i)=>!v||!Number.isFinite(+v)||Math.abs(+v)>limits[i])} onClick={()=>consent(4,values.map(v=>Math.round(+v*100)))}>应用</button></div>
        </Box>
        <Box heading="屏幕检查" kicker="EPD0426A02">
          <div className="actions"><button className="btn" onClick={()=>setMeter(true)}>测量旧字残影<ArrowRight/></button></div>
        </Box>
        {showMeter&&<Popup title="旧字测量" close={()=>setMeter(false)} wide>
          <iframe className="badgeMeter" sandbox="allow-scripts" title="等级标签测量" src="./meter.html" referrerPolicy="no-referrer"/>
        </Popup>}
        <Box heading="重启与重置">
          <div className="zone">
            <button className="btn" disabled={disabled||!a.usb} onClick={()=>reset(5,'申请重启','运行中的页面会关闭，空气数据需要重新稳定。')}><RotateCw/>重启卡片</button>
            <button className="btn" disabled={disabled} onClick={()=>reset(6,'恢复默认设置','还原显示、按键、小智、续航和校准，删除 Home Assistant 上报配对。')}>恢复默认设置</button>
            {a.panelSettings&&<button className="btn danger" disabled={disabled} onClick={()=>reset(7,'忘记所有配对设备','所有手机、电脑和浏览器都要重新配对。保留 Wi-Fi 和 Home Assistant。')}>忘记所有配对设备</button>}
          </div>
        </Box>
      </div>
    </div>
  </>
}

const entry='inkcard://connect'
type NRecord={recordType:string,encoding?:string,data:DataView}
type Ndef={
  scan:(o:{signal:AbortSignal})=>Promise<void>
  write:(x:unknown,o:{signal:AbortSignal,overwrite:boolean})=>Promise<void>
  onreading:(e:{message:{records:NRecord[]}})=>void
  onreadingerror:()=>void
}
const NdefReader=(window as unknown as {NDEFReader?:new()=>Ndef}).NDEFReader
export function NFC(){
  const {busy,dev,run,previewing,confirm}=useCard(),s=useStorage()
  const [text,edit]=useState(entry),[read,display]=useState<string>()
  const bytes=encoder.encode(text)
  let reason=''
  try{validate(5,bytes);check(!!text.trim(),'请输入标签内容')}catch(e){reason=errorText(e)}
  const url=text.startsWith('https://')||text===entry
  const exists=occupied(s.files,5)
  const direct=(write:boolean)=>run(write?'请贴近要写入的标签':'请将标签靠近手机',async(signal)=>{
    if(!NdefReader)throw Error('当前浏览器不支持 Web NFC')
    const local=new AbortController()
    signal.addEventListener('abort',()=>local.abort(),{once:true})
    const reader=new NdefReader()
    const t=setTimeout(()=>local.abort(),30000)
    try {
      if(write){
        await reader.write({records:[url?{recordType:'url',data:text}:{recordType:'text',lang:'zh',data:text}]},{signal:local.signal,overwrite:true})
        return '已写入。可重新读取核对内容'
      }
      const received=await new Promise<string>((resolve,reject)=>{
        reader.onreading=e=>{
          try {
            const records=e.message.records.slice(0,16).map(r=>{
              if(!['url','absolute-url','text'].includes(r.recordType)||!r.data)return '［'+r.recordType+'］'
              return new TextDecoder(r.encoding||'utf-8').decode(r.data).slice(0,512)
            })
            resolve(records.join('\n')||'空标签')
          }catch(err){reject(err)}
        }
        reader.onreadingerror=()=>reject(Error('无法读取该标签，请确认支持 NDEF'))
        local.signal.addEventListener('abort',()=>reject(Error('本次读取已结束')),{once:true})
        reader.scan({signal:local.signal}).catch(reject)
      })
      display(received)
    }finally{clearTimeout(t);local.abort()}
  },{cancel:true,refresh:false})
  return <>
    <HomeCheck files/>
    <div className="split">
      <div className="stack">
        <Box heading="卡片标签内容" kicker="NDEF" action={s.refetch}>
          <div className="stack">
            <div className="soft">先把内容保存到 TF 卡，随后在「功能 → NFC 标签 → 写入 NFC.TXT」核对并按中键确认。只写入文件不会改动标签。</div>
            <div className="quick"><button className="btn btn-sm" onClick={()=>edit(entry)}>一碰连接</button>
              <button className="btn btn-sm" onClick={()=>edit('https://jasonbrom.github.io/BK7258-InkCard/')}>项目管理页</button>
              <button className="btn btn-sm" onClick={()=>edit('')}>清空输入</button></div>
            <label>单行文本或 HTTPS 网址<input maxLength={90} className="input" value={text} onChange={e=>edit(e.target.value)} placeholder="标签内容"/></label>
            <div className="flexline"><small className="quiet">{text===entry?'碰一碰入口':url?'HTTPS':'文本'}</small><span className="mono">{bytes.length} / {url?48:38} B</span></div>
            {reason&&<div className="warn">{reason}</div>}
            {s.state||exists&&<div className="stored"><button className="entry" disabled={s.blocked} onClick={()=>run('读取标签模板',async(signal,p)=>{
              const b=await dev.transfer(5,0,null,p,signal)
              edit(decoder.decode(b).replace(/\r?\n$/,''))
            })}>读取 TF 模板</button>{s.tools(5)}</div>}
          </div>
          <div className="actions">
            <button className="btn" disabled={!!busy||!!reason} onClick={()=>run('保存模板',async()=>save('NFC.TXT',bytes,'text/plain'),{refresh:false})}><Download/>导出 TXT</button>
            <button className="btn btn-primary" disabled={s.blocked||!!reason||!s.writable} onClick={()=>s.putFiles(async()=>[{t:5,bytes}],exists?[fileName(5)]:[])}><Upload/>{previewing?'预览写入':'写入 TF 卡'}</button>
          </div>
        </Box>
        <Box heading="读写外部标签" kicker="WEB NFC">
          <p>{NdefReader?'使用此设备的 NFC 感应区读取 NDEF，或把上方内容写入可写标签。网页不会打开读到的链接。':'当前环境不提供 Web NFC。可使用带 NFC 的安卓手机和原生客户端，在手机上读写 NDEF 标签。'}</p>
          {read&&<pre className="soft wrap">{read}</pre>}
          {NdefReader&&<div className="actions"><button disabled={!!busy} className="btn" onClick={()=>direct(false)}><Nfc/>读取标签</button>
            <button className="btn btn-neutral" disabled={!!busy||!!reason} onClick={()=>confirm('覆盖外部 NFC 标签','接下来触碰的可写 NDEF 标签将被覆盖。请移开其他卡片，并核对内容。\n'+text,()=>direct(true),'确认写入',true)}>写入外部标签</button></div>}
        </Box>
      </div>
      <Box heading="一碰连接" kicker="ANDROID" className="tagFrame">
        <img src={png('tag_connect')} alt="卡片上的碰一碰入口写入确认页"/>
        <p>在卡片「功能 → NFC 标签」中可直接选「写入碰一碰入口」。要连接时打开「设置 → 连接设备」，用安卓手机贴近背面。首次配对请核对两端的六位数字。</p>
        <p>入口只含连接地址。写入会覆盖原标签，请先核对内容。</p>
      </Box>
    </div>
  </>
}
import {inspectOTA,Receipt} from './ota'
export function Upgrade(){
  const {a,dev,busy,previewing,isNative,confirm,run,setConnection}=useCard()
  const [pkg,show]=useState<Package|null>(null),[checked,verify]=useState(''),[phase,set]=useState('')
  const input=useRef<HTMLInputElement>(null)
  const image=useRef<Uint8Array|undefined>(undefined)
  const wlan=isNative&&!previewing&&dev.link.name.startsWith('Wi-Fi')
  const active=a.firmware.split('.').reduce((x,n)=>x*256+(+n),0)
  const bluetooth=!previewing&&dev.link.name.startsWith('蓝牙')&&(isNative||!!dev.link.update)
  const available=wlan||bluetooth&&active>=0x40003
  const prepared=!!pkg&&!busy&&available&&!a.page&&!a.view&&!a.running&&!a.paused&&a.usb
  useEffect(()=>{verify('');set('')},[dev,a.firmware])
  async function pick(files?:File[]){
    await run('校验本地升级包',async()=>{
      show(null);set('');verify('');image.current=undefined
      const pack=isNative?await appJSON<Package|null>('PickOTA'):await inspectOTA(files||[])
      if(pack&&!isNative)image.current=new Uint8Array(await files!.find(f=>f.name===pack.File)!.arrayBuffer())
      show(pack);if(pack)return '本地格式与完整性校验通过'
    },{refresh:false})
  }
  function update(install:boolean){
    if(!pkg||!prepared)return
    run(install?'安装并等待卡片重启':'发送测试包，卡片只做校验',async(_,p)=>{
      set('');verify('')
      const timer=isNative?setInterval(()=>invoke('Progress').then(n=>p(n,pkg.Bytes)).catch(()=>{}),450):undefined
      try {
        const r=isNative?await appJSON<Receipt>('Update',pkg.SHA256,install):await dev.update(image.current!,pkg,install,p)
        if(install){
          if(r.Rebooting && !r.Running && bluetooth){
            const msg='卡片已回读升级包，蓝牙将在重启时断开。重启后请重新连接并核对版本。'
            set(msg);return msg
          }
          check(r.Running&&r.Version===pkg.Version,'尚未确认新固件，请查看卡片版本，勿重复提交')
          set('已重新连接，正在运行 '+version(r.Version))
        }else{
          check(r.Bytes===pkg.Bytes,'设备返回的校验字节数不符')
          verify(pkg.SHA256)
          set('设备已校验 '+humanSize(r.Bytes)+'，没有写入固件分区')
        }
      }finally{clearInterval(timer)}
    },{refresh:!install||!bluetooth})
  }
  return <>
    <HomeCheck/>
    <div className="split">
      <Box heading={bluetooth?'蓝牙升级':isNative?'无线升级':'升级包检查'} kicker="OTA / RBL">
        <div className="stack">
          {!available&&<div className="soft">{bluetooth?'当前固件只能用蓝牙管理。请先通过 USB 或 Wi-Fi 更新至 4.0.3 或更高版本。':
            isNative?'通过 Wi-Fi 或蓝牙连接，再接好 USB 电源。':'浏览器支持本地检查。使用支持 Web Bluetooth 的浏览器与卡片建立蓝牙连接后可升级。'}</div>}
          {available&&bluetooth&&<div className="soft">请保持设备靠近，传输期间保持窗口在前台。先试传到内存，再单独确认安装。</div>}
          <input type="file" hidden multiple accept=".json,.rbl" ref={input} onChange={e=>{
            const files=Array.from(e.target.files||[]);e.target.value=''
            if(files.length)pick(files)
          }}/>
          <button className="drop" disabled={!!busy} onClick={()=>isNative?pick():input.current?.click()}>
            <FolderOpen/><span>选择升级包<small>{isNative?'选择与 app_pack.rbl 同目录的 ota.json':'同时选中 ota.json 和 app_pack.rbl'}</small></span>
          </button>
          {pkg&&<div>
            <Row name="目标版本">{version(pkg.Version)} {active>=pkg.Version?'· 非更新版本':''}</Row>
            <Row name="设备">{pkg.Target}</Row><Row name="升级镜像">{pkg.File} · {humanSize(pkg.Bytes)}</Row>
            <Row name="SHA-256"><code className="wrap">{pkg.SHA256}</code></Row>
            <p><FileCheck2/> 本地校验通过。请另行核对发布者与哈希值。</p>
          </div>}
          {phase&&<div className="soft"><CheckCircle/> {phase}</div>}
          {<div className="actions">
            {!available&&<button className="btn" disabled={!!busy} onClick={()=>setConnection(true)}>管理连接</button>}
            <button className="btn" disabled={!prepared} onClick={()=>update(false)}>{bluetooth?<Bluetooth/>:<Wifi/>}仅在卡片校验</button>
            <button className="btn btn-primary" disabled={!prepared||!pkg||pkg.Version<=active||pkg.SHA256!==checked} onClick={()=>confirm('安装固件 '+version(pkg!.Version),'即将写入更新并重启卡片。请保持 USB 供电，勿取出 TF 卡。更新期间会暂停空气采样。',()=>update(true),'核对并安装',true)}>安装并重启</button>
          </div>}
        </div>
      </Box>
      <Box heading="更新条件" kicker="BK7258">
        <Row name={previewing?'模拟固件':'当前固件'}>{a.firmware}</Row>
        <Row name="卡片电源">{previewing?'需实机':power(a)}</Row>
        <Row name="管理通道">{dev.link.name}</Row>
        <Row name="设备状态">{previewing?'未连接':a.running?'采集中':a.paused?'传感器恢复中':a.page||a.view?'请回空气主页':'主页空闲'}</Row>
        <p>安装后卡片会重启。{bluetooth?'重新连接可核对版本。':'客户端将重新核对版本。'}</p>
        <p>首次刷写或 3.x 迁移请用有线工具。请勿把 all-app.bin 当作 RBL 使用。</p>
        <InfoLink path="/blob/main/docs/firmware.md">固件构建与升级说明</InfoLink>
      </Box>
    </div>
  </>
}
