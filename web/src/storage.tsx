import {useEffect,useState} from 'react'
import {ArrowDownToLine,RefreshCw,Trash2} from 'lucide-react'
import {useCard,errorText} from './session'
import {Contents,fileName,Type,check,isOriginal,Original,MAX_ORIGINAL} from './protocol'
import {validate} from './media'

export type Item={t:Type,bytes:Uint8Array,i?:number}
type Target={t:Type,i?:number}
export const occupied=(list:Contents|undefined,t:Type,i=0)=>!!list&&(t===1?list.photos.includes(i):t===4?list.games.includes(i):isOriginal(t)?list.slots[t-10].includes(i):!!list.sizes[t])
export const firstFree=(ids:number[],count:number)=>Array.from({length:count},(_,k)=>k).find(i=>!ids.includes(i))??0
export function useStorage(){
  const {a,dev,previewing,run,confirm,download,busy}=useCard()
  const [files,show]=useState<Contents>()
  const [loading,set]=useState(true),[error,issue]=useState(''),[rev,next]=useState(0)
  const reload=()=>next(n=>n+1)
  useEffect(()=>{
    let live=true
    if(a.running){
      issue('采集时暂不能访问 TF 文件');set(false);show(undefined)
    }else{
      set(true);issue('')
      dev.list().then(v=>{if(live)show(v)}).catch(e=>{
        if(live){issue(errorText(e));show(undefined)}
      }).finally(()=>{if(live)set(false)})
    }
    return ()=>{live=false}
  },[rev,dev,a.epoch,a.running])
  const home=previewing||(!a.page&&!a.view&&!a.running)
  const writable=home||(!a.running&&!!(a.flags&32768))
  const blocked=!!busy||loading||!files||!!error
  const checkList=async(items:Target[])=>{
    const now=await dev.list()
    check(files&&files.epoch===now.epoch&&items.every(({i,t})=>occupied(files,t,i)===occupied(now,t,i)),'TF 目录已变化，请刷新后重试')
    return now
  }
  const fastBooks=!previewing&&!!(a.flags&32768)&&!!dev.link.push
  function putBook(t:Original,i:number,file:File,after:()=>void){
    check(fastBooks&&file.size<=MAX_ORIGINAL,'请通过蓝牙或 Wi-Fi 连接 4.0.15 及以上固件')
    const dest=fileName(t,i)
    confirm('原书快传',file.name+' → '+dest+'\n分块写入 TF 卡，校验通过后加入书架。传输期间请保持连接。',()=>
      run('原书快传 · 校验和写入',async(signal,p)=>{
        const now=await checkList([{t,i}])
        check(!occupied(now,t,i)&&!now.cut&&now.books<128,'书架已变化，请刷新')
        try{
          await dev.uploadOriginal(t,i,file,p,signal)
          after()
          return '设备已确认 · '+dest
        }finally{reload()}
      },{cancel:true}),'开始快传')
  }
  function putFiles(items:()=>Promise<Item[]>,overwriteNames:string[],after?:()=>void){
    const title=overwriteNames.length?'替换已有文件':'写入 TF 卡'
    const message=(previewing?'预览期间文件只在内存中，刷新网页后清空。':'写入时请保留 TF 卡并保持供电。')+
      (overwriteNames.length?'\n将替换 '+overwriteNames.join('、')+'。需要保留的文件请先导出。':'')
    confirm(previewing?'写入预览空间':title,message,()=>run('正在校验和写入',async(s,p)=>{
      const data=await items()
      for(const {bytes,t} of data)validate(t,bytes)
      const list=await checkList(data)
      let ok=0
      const total=data.reduce((x,item)=>x+item.bytes.length,0)
      try{
        for(const {t,i=0,bytes} of data){
          const overwrite=overwriteNames.includes(fileName(t,i))
          check(overwrite===occupied(list,t,i),'保存位置有变化')
          await dev.transfer(t,i,bytes,x=>p(ok+x,total),s,overwrite)
          ok+=bytes.length
        }
        after?.()
        return (previewing?'预览已更新 · ':'设备已确认 · ')+data.map(({t,i})=>fileName(t,i)).join('、')
      }catch(e){
        if(ok)throw Error('正文已写入，但书封没有完成。'+errorText(e))
        throw e
      }finally{reload()}
    },{cancel:true}),overwriteNames.length?'确认替换':previewing?'预览写入':'写入',!!overwriteNames.length)
  }
  function remove(t:Type,i:number){
    const name=fileName(t,i)
    confirm('移除 '+name,(previewing?'从预览空间移除。':'文件将从卡片的可用目录中移除。需要保留请先导出。')+
      (t===2?' 书封仍可单独管理。':''),()=>{
      run('移除文件',async(s,p)=>{
        await checkList([{t,i}])
        await dev.transfer(t,i,'remove',p,s)
        reload()
        return '已移除 '+name
      })
    },'确认移除',true)
  }
  const refetch=<button className="btn btn-square btn-sm" aria-label="刷新 TF 目录" onClick={reload} disabled={!!busy||loading}><RefreshCw className={loading?'rot':''}/></button>
  const state=loading?<p>正在读取目录…</p>:error?<div className="warn">{error}</div>:null
  const tools=(t:Type,i=0)=><div className="inlineSet">
    <button className="btn btn-square btn-sm" aria-label={'导出 '+fileName(t,i)} disabled={blocked} onClick={()=>download(t,i)}><ArrowDownToLine/></button>
    {(t<6||isOriginal(t))&&<button className="btn btn-square btn-sm" aria-label={'移除 '+fileName(t,i)} disabled={blocked||!writable} onClick={()=>remove(t,i)}><Trash2/></button>}
  </div>
  return {files,state,loading,reload,home,writable,blocked,refetch,tools,putFiles,putBook,fastBooks}
}
export type Storage=ReturnType<typeof useStorage>
