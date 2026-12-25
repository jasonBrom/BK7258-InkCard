import {createContext,useCallback,useContext,useEffect,useRef,useState,ReactNode} from 'react'
import {Air,Controller,Link,Progress,Type,fileName} from './protocol'
import {trackTransfer,TransferInfo} from './progress'
import {Demo,simulated} from './demo'
import {parseSnapshot,trialReady} from './protocol'
import {appendHistory,stale} from './data'
import {appJSON,native,HostInfo,nativeLink,save} from './desktop'

function preview(){
  const now=Date.now()
  return Array.from({length:155},(_,i)=>({...parseSnapshot(simulated(i)),at:now-(155-i)*3000}))
}
export type Alert={message:string,kind:'ok'|'err'|'info'}
export function errorText(err:unknown){
  const s=err instanceof Error?err.message:String(err)
  if((err as Error)?.name==='AbortError')return '本次操作已取消'
  if(/cancelled|no (port|device) selected|user denied/i.test(s))return '已取消选择设备'
  return s||'操作没有完成，请检查连接'
}
type Work=(signal:AbortSignal,progress:Progress)=>Promise<string|void>
function useCardState(){
  const [dev,change]=useState(()=>new Controller(new Demo()))
  const current=useRef(dev)
  const [log,setLog]=useState<Air[]>(preview)
  const [a,setAir]=useState<Air>(log.at(-1)!)
  const [issue,setIssue]=useState('')
  const [note,tell]=useState<Alert>()
  const [busy,setBusy]=useState('')
  const [meter,setMeter]=useState<TransferInfo>()
  const [picking,setPicking]=useState(false)
  const [modal,setModal]=useState<{title:string,detail:string,ok:string,risky:boolean,run:()=>void}>()
  const [connection,setConnection]=useState(false)
  const task=useRef<AbortController|undefined>(undefined)
  const locked=useRef(false)
  const polling=useRef(false)
  const previewing=dev.link instanceof Demo
  const [isNative,setNative]=useState(native)
  const [picture,setPicture]=useState<{url:string,index:number,epoch:number}>()
  const accept=useCallback((air:Air,d:Controller,reset=false)=>{
    if(d!==current.current)return
    setAir(air)
    setLog(h=>appendHistory(reset?d.link instanceof Demo?preview():[]:h,air));setIssue('')
    setPicture(pic=>!reset&&air.page===1&&air.view===2&&air.photo===pic?.index&&air.epoch===pic.epoch?pic:undefined)
  },[])
  const refresh=useCallback(async(d:Controller=current.current)=>{
    const a=await d.air();accept(a,d);return a
  },[accept])
  const install=useCallback(async(link:Link)=>{
    const d=new Controller(link)
    let data:Air
    try {
      data=await d.air()
      // Only dismiss the unlocked pairing page. Never interrupt a pending
      // request, a book, a recording or any other activity on the card.
      if(data.view===37&&data.ownerScreen===1&&!data.running&&data.confirm!==1){
        try { await d.action(0);data=await d.air() } catch { /* still usable for status */ }
      }
      link.onReady?.(data)
    }catch(err){await link.close().catch(()=>{});throw err}
    const old=current.current
    current.current=d;change(d)
    accept(data,d,true)
    await old.link.close().catch(()=>{})
    setConnection(false)
  },[accept])
  useEffect(()=>{
    const t=setTimeout(()=>setNative(native()),320)
    return ()=>clearTimeout(t)
  },[])
  useEffect(()=>{
    if(!isNative)return
    let stopped=false
    appJSON<HostInfo|null>('Current').then(info=>{
      if(info&&!stopped&&current.current.link instanceof Demo)return install(nativeLink(info))
    }).catch(e=>{if(!stopped)tell({kind:'err',message:errorText(e)})})
    return ()=>{stopped=true}
  },[isNative,install])
  useEffect(()=>{
    if(!note)return
    const timer=setTimeout(()=>tell(undefined),note.kind==='err'?10500:5000)
    return ()=>clearTimeout(timer)
  },[note])
  useEffect(()=>{
    async function poll(){
      if(locked.current||polling.current||picking||(document.hidden&&dev.link instanceof Demo))return
      polling.current=true
      try{await refresh(dev)}
      catch(e){if(dev===current.current){
        setIssue(errorText(e));setAir(a=>Date.now()-a.at>17000?stale(a):a)
      }}finally{polling.current=false}
    }
    const t=setInterval(poll,3000)
    return ()=>clearInterval(t)
  },[dev,picking,refresh])
  function notice(message:string,kind:Alert['kind']='info'){tell({message,kind})}
  function confirm(title:string,detail:string,run:()=>void,ok='继续',risky=false){
    if(locked.current)return
    setModal({title,detail,ok,risky,run})
  }
  async function run(title:string,fn:Work,o:{cancel?:boolean,refresh?:boolean,cycles?:boolean}={}) {
    if(locked.current){notice('请等待当前操作完成');return false}
    locked.current=true;setBusy(title);setMeter(undefined)
    const abort=new AbortController(),track=trackTransfer(o.cycles)
    let accepting=true
    task.current=o.cancel?abort:undefined
    try{
      const result=await fn(abort.signal,(n,len)=>{
        if(!accepting||abort.signal.aborted)return
        const info=track(Number(n),len,performance.now())
        if(info)setMeter(info)
      })
      accepting=false
      setMeter(undefined)
      if(result)notice(result,'ok')
      if(o.refresh!==false && current.current===dev){
        await refresh(dev).catch(e=>setIssue(errorText(e)))
      }
      return true
    }catch(err){notice(errorText(err),'err');return false}
    finally{accepting=false;locked.current=false;task.current=undefined;setMeter(undefined);setBusy('')}
  }
  function action(id:number,i=0){
    return run(id===14?'正在清屏':'切换卡片页面',async()=>{
      await dev.action(id,i)
      if(id!==11)setPicture(undefined)
    })
  }
  function trial16(){
    if(previewing||!trialReady(a))return
    const target=a.grayCover?'本书封面':'卡片上的当前照片'
    confirm(a.fast16?'仅试一次 16 灰快显':'仅预览一次 16 灰',
      target+'将使用实验波形多次全刷，可能产生残影或损伤屏幕。请在常温下保持 USB 供电，等画面稳定后再操作。不会改变日常设置。'+(a.fast16?'如需先清屏，请改在卡片上选择。':''),
      ()=>run('正在显示 16 灰，请保持 USB 供电',async()=>{
        if(dev!==current.current)throw Error('连接已变化，请重新确认')
        const last=await dev.preview16(a)
        if(dev!==current.current)throw Error('连接已变化，无法核对本次结果。请勿连续重试。')
        setPicture(undefined)
        accept(last,dev)
        return last.fast16?'卡片已完成 16 灰快显':'卡片已完成一次 16 灰刷新'
      },{refresh:false}),'接受风险并预览',true)
  }
  function consent(kind:number,values:number[]=[]){
    if(previewing){setConnection(true);return}
    return run('等待设备应答',async()=>{
      await dev.consent(kind,values)
      return '已发出申请，请在卡片上核对并确认'
    })
  }
  function download(t:Type,i=0){
    return run('正在读取 '+fileName(t,i),async(s,p)=>{
      const bytes=await dev.transfer(t,i,null,p,s)
      await save(fileName(t,i),bytes,t===7||t===8?'text/csv':'application/octet-stream')
      return '校验通过，已提交保存'
    },{cancel:true,refresh:false})
  }
  function cancelWork(){
    if(!task.current)return
    task.current.abort()
    task.current=undefined
    setBusy('正在取消，等待当前分块结束')
    setMeter(undefined)
  }
  return {dev,a,log,previewing,isNative,note,issue,notice,refresh,run,busy,meter,abort:task.current,cancelWork,
    confirm,modal,setModal,install,connection,setConnection,picking,setPicking,action,trial16,consent,download,picture,setPicture}
}
type Session=ReturnType<typeof useCardState>
const Context=createContext<Session|null>(null)
export function Provider({children}:{children:ReactNode}){
  const s=useCardState()
  return <Context.Provider value={s}>{children}</Context.Provider>
}
export function useCard(){return useContext(Context)!}
