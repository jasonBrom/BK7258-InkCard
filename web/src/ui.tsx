import {ReactNode,useEffect,useRef,useState} from 'react'
import {X,ArrowRight,Check,CircleAlert,Info,RefreshCw,UploadCloud,Usb,Wifi,Bluetooth,ShieldCheck,Unplug,Link2,LoaderCircle,ChevronRight} from 'lucide-react'
import {Config,connectWeb,remembered,clearBrowserKey,Method} from './link'
import {appJSON,BoardPort,connectNative} from './desktop'
import {directIP,loadHost} from './hosts'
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
  const url=source+path
  if(isNative)return <><button className="textBtn" onClick={()=>{
    navigator.clipboard.writeText(url).then(()=>expand(true),()=>expand(true))
  }}>{children} · 复制链接<ChevronRight/></button>{expanded&&<code className="wrap">{url}</code>}</>
  return <a target="_blank" className="textBtn" href={url} rel="noreferrer">{children}<ChevronRight/></a>
}
function Connect(){
  const {dev,a,previewing,isNative,install,setConnection,picking,setPicking}=useCard()
  const [choice,setChoice]=useState<Method>('serial')
  const [ip,target]=useState('')
  const [lan,setLan]=useState('')
  const [port,choose]=useState('')
  const [ports,found]=useState<BoardPort[]>([])
  const [slot,select]=useState(-1)
  const [saved,has]=useState(-1)
  const [code,show]=useState('')
  const [error,bad]=useState('')
  const close=()=>setConnection(false)
  const loadPorts=()=>appJSON<BoardPort[]>('Ports').then(p=>{
    found(p||[]);choose(p?.[0]?.Name||'')
  }).catch(e=>bad(errorText(e)))
  useEffect(()=>{
    if(isNative){
      loadPorts()
      const {last,lan:router}=loadHost()
      if(last){select(last.slot);setChoice(last.method)}
      setLan(router);target(router)
    }else{
      if(!navigator.serial&&navigator.bluetooth)setChoice('bluetooth')
      remembered().then(k=>{select(k);has(k)}).catch(()=>bad('请允许浏览器使用本地存储，以便记住授权'))
    }
  },[isNative])
  async function start(){
    setPicking(true);bad('')
    try {
      if(previewing) {
        const conf:Config={method:choice,pair:slot<0,slot,target:choice==='wifi'?ip.trim():port}
        const link=await (isNative?connectNative:connectWeb)(conf,show)
        await install(link)
      } else await install(new Demo())
    } catch(e){bad(errorText(e))}
    finally{show('');setPicking(false)}
  }
  const unsupported=!isNative&&(choice==='wifi'||choice==='serial'&&!navigator.serial||choice==='bluetooth'&&!navigator.bluetooth)
  return <Popup title={previewing?'连接 InkCard':'已连接的卡片'} close={picking?undefined:close}>
    {previewing?<><div className="tabs tabs-box">{(['serial','bluetooth','wifi'] as Method[]).map((m,i)=>{
      const Icon=[Usb,Bluetooth,Wifi][i]
      return <button key={m} className={'tab '+(choice===m?'tab-active':'')} disabled={picking} onClick={()=>{setChoice(m);bad('')}}>
        <Icon/>{['USB','蓝牙','Wi-Fi'][i]}</button>})}</div>
    {unsupported?<div className="soft">
      {choice==='wifi'?'普通网页无法直接访问卡片的 TCP 管理端口。请使用桌面或安卓客户端通过 Wi-Fi 连接。':choice==='serial'?'当前浏览器无法使用 Web Serial。请用桌面版 Chrome 或 Edge 连接数据线。':'此浏览器不支持 Web Bluetooth。请试用 Chrome，或安装原生客户端。'}<br/>
      <InfoLink path="/blob/main/docs/clients.md">查看客户端</InfoLink>
    </div>:<>
      {isNative&&choice==='serial'&&<label>设备串口<span className="inlineSet"><select className="select" disabled={picking} value={port} onChange={e=>choose(e.target.value)}>
        {!ports.length&&<option value="">未检测到卡片</option>}
        {ports.map(p=><option key={p.Name} value={p.Name}>{p.Name}{p.Known?' · 本机已配对':''}</option>)}
      </select><button className="btn btn-square" aria-label="刷新串口" disabled={picking} onClick={loadPorts}><RefreshCw/></button></span></label>}
      {choice==='wifi'&&<><label>卡片 IP<input className="input" disabled={picking} value={ip} placeholder="从卡片的设备管理页查看" inputMode="decimal" onChange={e=>target(e.target.value)}/></label>
      <div className="soft"><strong>连不上路由器里的卡片？</strong><br/>
        4.0.2 起可在卡片「设置 → 临时直连」开启热点。电脑手动加入屏幕所示的 InkCard 网络，再填入地址。
        <div className="flex flex-wrap gap-2 mt-2">
          {lan&&<button type="button" className="btn btn-sm" disabled={picking} onClick={()=>{target(lan);bad('')}}>上次局域网</button>}
          <button type="button" className="btn btn-sm" disabled={picking} onClick={()=>{target(directIP);bad('')}}>填入直连地址</button>
        </div>
      </div></>}
      <label>授权方式<select className="select" disabled={picking} value={slot} onChange={e=>select(Number(e.target.value))}>
        <option value={-1}>首次连接 · 在卡片上授权</option>
        {(isNative||saved>=0)&&[0,1,2,3].map(i=><option value={i} key={i}>已有授权 · 槽位 {i+1}{saved===i?'（上次使用）':''}</option>)}
        {isNative&&<option value={4}>沿用原电脑配对</option>}
      </select></label>
      {code?<div className="pair"><strong>{code}</strong>核对卡片上的数字，一致时短按中键</div>:
      <div className="soft"><ShieldCheck/> {slot<0?'卡片打开「设置 → 设备管理」或停在直连密码页。核对两端六位数，相同再按中键。':
        choice==='bluetooth'?'在卡片设置里打开「设备管理」启用蓝牙。连接成功后可从客户端返回空气页。':
        choice==='wifi'?'让电脑与卡片接入同一局域网，完成连接后回到空气主页。':'使用支持数据的 USB 线，并退出其他占用串口的程序。'}</div>}
      {!isNative&&saved>=0&&!picking&&<details><summary>移除浏览器授权</summary>
        <p>删除本机密钥后需要重新配对。卡片上的槽位要另行撤销。</p>
        <button className="btn btn-sm" onClick={()=>clearBrowserKey().then(()=>{has(-1);select(-1)}).catch(e=>bad(errorText(e)))}>确认移除本机密钥</button></details>}
    </>}</>:<div><Row name="连接方式">{dev.link.name}</Row><Row name="固件">{a.firmware}</Row><Row name="屏幕">{pageFor(a.page,a.view)}</Row><Row name="已授权客户端">{a.owners} / 4</Row>
      <p>断开后会回到样机预览，TF 上正在运行的采集任务会继续。</p></div>}
    {error&&<div className="warn" role="alert">{error}</div>}
    <div className="actions">
      <button className="btn" onClick={close} disabled={picking}>返回</button>
      {(!previewing||!unsupported)&&<button className="btn btn-primary" disabled={picking||previewing&&isNative&&((choice==='serial'&&!port)||(choice==='wifi'&&!ip))} onClick={start}>
        {picking?<><LoaderCircle className="rot"/>请稍候</>:previewing?<><Link2/>连接设备</>:<><Unplug/>断开连接</>}</button>}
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
