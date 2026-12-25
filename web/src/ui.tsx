import {ReactNode,useEffect,useRef,useState} from 'react'
import {X,ArrowRight,Check,CircleAlert,Info,RefreshCw,UploadCloud,Usb,Wifi,Bluetooth,ShieldCheck,Unplug,Link2,LoaderCircle,ChevronRight} from 'lucide-react'
import {Config,connectWeb,remembered,clearBrowserKey,Method} from './link'
import {appJSON,BoardPort,connectNative,invoke} from './desktop'
import {loadHost} from './hosts'
import {Demo} from './demo'
import {useCard,errorText} from './session'
import {pageFor} from './protocol'
import {source} from './data'
export function Box({heading,kicker,action,children,className=''}:{heading:string,kicker?:string,action?:ReactNode,children:ReactNode,className?:string}){
  return <section className={'panel '+className}><header className="cap"><div><h2>{heading}</h2>{kicker&&<span className="micro">{kicker}</span>}</div>{action}</header>{children}</section>
}
export function Row({name,children}:{name:string,children:ReactNode}){
  return <div className="keyValue"><span>{name}</span><strong>{children}</strong></div>
}
export function Choose({accept,children,pick,disabled=false}:{accept:string,children:ReactNode,pick:(file:File)=>void,disabled?:boolean}){
  const input=useRef<HTMLInputElement>(null)
  return <><input hidden aria-hidden ref={input} type="file" accept={accept} onChange={ev=>{
    const file=ev.currentTarget.files?.[0];ev.currentTarget.value=''
    if(file)pick(file)
  }}/><button className="drop" disabled={disabled} onClick={()=>input.current?.click()}
      onDragOver={e=>{e.preventDefault();e.dataTransfer.dropEffect='copy'}}
      onDrop={e=>{e.preventDefault();if(!disabled&&e.dataTransfer.files?.[0])pick(e.dataTransfer.files[0])}}>
    <UploadCloud size={23}/><span>{children}</span></button></>
}
export function HomeCheck({title='写入前请回到空气主页',files=false}:{title?:string,files?:boolean}){
  const {a,action,busy,previewing}=useCard()
  if(files&&(a.flags&32768)&&!a.running)return null
  if(!previewing && a.view===37)return null
  if(!previewing && a.running)return <div className="warn">卡片正在采集。请等待任务完成，或在「气体实验室」停止任务。</div>
  if(!previewing && (a.page!==0||a.view!==0))return <div className="warn flexline">{title}<button className="btn btn-sm" disabled={!!busy} onClick={()=>action(0)}>回到主页<ArrowRight/></button></div>
  return null
}
export function Popup({title,close,children,wide=false}:{title:string,close?:()=>void,children:ReactNode,wide?:boolean}){
  const ref=useRef<HTMLDialogElement>(null)
  useEffect(()=>{const x=ref.current!;x.showModal();return ()=>x.close()},[])
  return <dialog ref={ref} className="modal" aria-label={title} onCancel={e=>{e.preventDefault();close?.()}} onClick={e=>{if(e.target===ref.current)close?.()}}>
    <div className={wide?'modal-box panel wideProof':'modal-box panel'}>
      <div className="flexline"><h2>{title}</h2>{close&&<button className="btn btn-ghost btn-sm btn-square" aria-label="关闭" onClick={close}><X/></button>}</div>
      {children}
    </div>
  </dialog>
}
export function InfoLink({path,children}:{path:string,children:ReactNode}){
  const {isNative}=useCard()
  const [expanded,expand]=useState(false)
  const bosch='https://www.bosch-sensortec.com/software/bme/docs/'
  const url=path==='bosch-record'?bosch+'process-steps/record-data.html':
    path==='bosch-coffee'?bosch+'overview/getting-started.html':source+path
  if(isNative)return <><button className="textBtn" onClick={()=>{
    invoke('Guide',path).then(ok=>expand(!ok),()=>expand(true))
  }}>{children}<ChevronRight/></button>{expanded&&<code className="wrap">{url}</code>}</>
  return <a target="_blank" className="textBtn" href={url} rel="noreferrer">{children}<ChevronRight/></a>
}
function Connect(){
  const {dev,a,previewing,isNative,install,setConnection,picking,setPicking}=useCard()
  const [choice,setChoice]=useState<Method>('bluetooth')
  const [ip,target]=useState('')
  const [port,choose]=useState('')
  const [ports,found]=useState<BoardPort[]>([])
  const [saved,has]=useState(-1)
  const [ready,setReady]=useState(false)
  const [repair,pairAgain]=useState(false)
  const [code,show]=useState('')
  const [error,bad]=useState('')
  const close=()=>setConnection(false)
  const loadPorts=()=>appJSON<BoardPort[]>('Ports').then(p=>{
    found(p||[]);choose(p?.find(item=>item.Known)?.Name||p?.[0]?.Name||'')
  }).catch(e=>bad(errorText(e)))
  useEffect(()=>{
    let active=true
    async function restore(){
      try{
        if(isNative){
          loadPorts()
          const {last,lan}=loadHost()
          if(last)setChoice(last.method)
          target(lan)
          const known:number=await invoke('SavedPair')
          if(active)has(known===-2?last?.slot??-1:Number.isInteger(known)&&known>=0&&known<=4?known:-1)
        }else{
          if(!navigator.bluetooth&&navigator.serial)setChoice('serial')
          const id=await remembered()
          if(active)has(id)
        }
      }catch{
        if(active){
          if(isNative)has(loadHost().last?.slot??-1)
          else bad('请允许浏览器保存配对信息')
        }
      }finally{if(active)setReady(true)}
    }
    void restore()
    return ()=>{active=false}
  },[isNative])
  const methods:Method[]=isNative?['bluetooth','serial','wifi']:['bluetooth','serial']
  const pairing=saved<0||repair
  async function start(){
    setPicking(true);bad('')
    try {
      if(previewing) {
        const conf:Config={method:choice,pair:pairing,slot:pairing?0:saved,target:choice==='wifi'?ip.trim():choice==='serial'?port:''}
        const link=await (isNative?connectNative:connectWeb)(conf,show)
        await install(link)
      } else await install(new Demo())
    } catch(e){bad(errorText(e))}
    finally{show('');setPicking(false)}
  }
  const unsupported=!isNative&&(choice==='wifi'||choice==='serial'&&!navigator.serial||choice==='bluetooth'&&!navigator.bluetooth)
  return <Popup title={previewing?'连接设备':'当前连接'} close={picking?undefined:close}>
    {previewing?<><div className="tabs tabs-box">{methods.map((m,i)=>{
      const Icon=[Bluetooth,Usb,Wifi][i]
      return <button key={m} className={'tab '+(choice===m?'tab-active':'')} disabled={picking} onClick={()=>{setChoice(m);bad('')}}>
        <Icon/>{['蓝牙','USB','Wi-Fi'][i]}</button>})}</div>
    {unsupported?<div className="soft">
      {choice==='serial'?'请用电脑上的 Chrome 或 Edge 连接数据线。':'浏览器不支持蓝牙，可使用 Chrome 或安装客户端。'}<br/>
      <InfoLink path="/blob/main/docs/clients.md">查看客户端</InfoLink>
    </div>:<>
      {isNative&&choice==='serial'&&<label>设备串口<span className="inlineSet"><select className="select" disabled={picking} value={port} onChange={e=>choose(e.target.value)}>
        {!ports.length&&<option value="">未检测到卡片</option>}
        {ports.map(p=><option key={p.Name} value={p.Name}>{p.Name}{p.Known?' · 本机已配对':''}</option>)}
      </select><button className="btn btn-square" aria-label="刷新串口" disabled={picking} onClick={loadPorts}><RefreshCw/></button></span></label>}
      {choice==='wifi'&&<label>卡片 IP<input className="input" disabled={picking} value={ip} placeholder="同一路由器下的地址" inputMode="decimal" onChange={e=>target(e.target.value)}/></label>}
      {code?<div className="pair"><strong>{code}</strong>与卡片一致时，短按中键</div>:
        <div className="soft"><ShieldCheck/> {pairing||choice==='bluetooth'?'在卡片上打开「设置 → 连接设备」。':
          choice==='wifi'?'卡片和电脑需接入同一局域网。':'使用 USB 数据线。'}{pairing?'首次配对请核对六位数。':''}</div>}
      {saved>=0&&!picking&&<div className="actions">
        <button type="button" className="textBtn" onClick={()=>{pairAgain(!repair);bad('')}}>{repair?'使用已有配对':'重新配对'}</button>
        {!isNative&&<details><summary>忘记本机配对</summary>
          <p>只删除此浏览器的配对记录。</p>
          <button className="btn btn-sm" onClick={()=>clearBrowserKey().then(()=>{has(-1);pairAgain(false)}).catch(e=>bad(errorText(e)))}>确认忘记</button>
        </details>}
      </div>}
    </>}</>:<div><Row name="连接方式">{dev.link.name}</Row><Row name="固件">{a.firmware}</Row><Row name="屏幕">{pageFor(a.page,a.view)}</Row></div>}
    {error&&<div className="warn" role="alert">{error}</div>}
    <div className="actions">
      <button className="btn" onClick={close} disabled={picking}>返回</button>
      {(!previewing||!unsupported)&&<button className="btn btn-primary" disabled={picking||previewing&&(!ready||isNative&&((choice==='serial'&&!port)||(choice==='wifi'&&!ip.trim())))} onClick={start}>
        {picking?<><LoaderCircle className="rot"/>{code?'等卡片确认':'正在连接'}</>:previewing?<><Link2/>{repair?'开始配对':choice==='bluetooth'?'搜索蓝牙设备':'连接设备'}</>:<><Unplug/>断开连接</>}</button>}
    </div>
  </Popup>
}
export function Overlays(){
  const {modal,setModal,connection,note,notice,busy,abort,meter,cancelWork}=useCard()
  return <>
    {connection&&<Connect/>}
    {modal&&<Popup title={modal.title} close={()=>setModal(undefined)}><p className="dialogBody">{modal.detail}</p><div className="actions">
      <button className="btn" onClick={()=>setModal(undefined)}>取消</button>
      <button className={'btn '+(modal.risky?'warnBtn':'btn-primary')} onClick={()=>{setModal(undefined);modal.run()}}>{modal.ok}</button>
    </div></Popup>}
    {busy&&<div role="status" className="work"><LoaderCircle className="rot"/>
      <div className="workInfo"><span>{busy}{meter?.speed&&` · ${meter.speed}`}</span>
        {meter&&<><div className="transferBar"><progress aria-label="传输进度" className="progress progress-primary" value={meter.percent} max="100"/><strong>{meter.percent===0&&!meter.position.startsWith('0 /')?'＜1':meter.percent}%</strong></div>
          <div className="transferMeta"><span>{meter.position}</span>{meter.estimate&&<span>{meter.estimate}</span>}</div></>}
      </div>
      {abort&&<button className="btn btn-sm" onClick={cancelWork}>取消</button>}</div>}
    {note?.message&&!connection&&<div role="status" className={'msg '+note.kind}>
      {note.kind==='ok'?<Check/>:note.kind==='err'?<CircleAlert/>:<Info/>}<span>{note.message}</span>
      <button aria-label="收起消息" onClick={()=>notice('')}><X/></button></div>}
  </>
}
