import {useEffect,useRef,useState} from 'react'
import {BookOpen,ChevronLeft,ChevronRight,HardDrive,Monitor,Upload,X} from 'lucide-react'
import {BitmapView} from './BitmapView'
import {Box,Choose,Row} from './ui'
import {useCard,errorText} from './session'
import {BookEntry,Jacket,check,fileName,LIMIT,MAX_ORIGINAL,Original,originalType,suffixes} from './protocol'
import {humanSize,validate} from './media'
import {Storage} from './storage'
import {Story} from './Story'
import {grayModes,proofModes} from './print'

const accepts=suffixes.map(s=>'.'+s.toLowerCase()).concat('.htm','.xhtml','.prc','.markdown').join(',')
type Pick={type:Original,name:string,source:File|Uint8Array}
const group=6
export function Books({store:s}:{store:Storage}){
  const {a,dev,previewing,busy,run,action,trial16,setPicture}=useCard()
  const [pick,choose]=useState<Pick>()
  const [rows,show]=useState<BookEntry[]>([]),[error,fail]=useState('')
  const [page,setPage]=useState(0),[loading,wait]=useState(false)
  const [cover,setCover]=useState<{entry:BookEntry,info:Jacket}>()
  // Rows are replaced on each directory revision, page or session change.
  // The six thumbnails stay in memory only. Never prefetch over BLE.
  const [jackets,remember]=useState(new Map<BookEntry,Jacket>())
  const preview=useRef<HTMLElement>(null)
  const list=s.files
  const start=Math.min(page,Math.max(0,Math.ceil((list?.books||0)/group)-1))*group
  const reserved=pick&&list?.slots[pick.type-10]
  const slot=reserved?Array.from({length:8},(_,i)=>i).find(i=>!reserved.includes(i)):undefined
  useEffect(()=>{
    let live=true
    fail('');show([]);wait(false);setCover(undefined);remember(new Map())
    if(!list)return
    if(!list.catalog){
      // 4.0.3 has managed slots, without remote access to directory titles.
      const items:BookEntry[]=[]
      list.slots.forEach((ids,k)=>ids.forEach(i=>items.push({type:(10+k) as Original,slot:i,
        index:-1,title:fileName((10+k) as Original,i),size:0,clipped:false})))
      show(items)
      return
    }
    if(!list.books)return
    wait(true)
    const read=async()=>{
      const items:BookEntry[]=[]
      for(let at=start;live&&at<Math.min(start+group,list.books);at+=3){
        items.push(...await dev.shelf(list,at))
      }
      if(live)show(items)
    }
    read().catch(e=>{if(live)fail(errorText(e))}).finally(()=>{if(live)wait(false)})
    return ()=>{live=false}
  },[dev,list,start])

  useEffect(()=>{
    if(cover&&rows.includes(cover.entry))preview.current?.scrollIntoView({block:'nearest'})
  },[cover,rows])
  function load(f:File){
    choose(undefined)
    run('检查原书',async()=>{
      const type=originalType(f.name)
      check(type,'请选择 EPUB、MOBI、AZW3 或下方列出的电子书')
      const cap=s.fastBooks?MAX_ORIGINAL:LIMIT[type]
      check(f.size>0&&f.size<=cap,s.fastBooks?'原书为空或超过 512 MiB':'当前连接每本最多 4 MiB，请使用新版蓝牙或 Wi-Fi 连接，或复制到 TF 的 BOOKS 目录')
      const bytes=validate(type,new Uint8Array(await (s.fastBooks?f.slice(0,128):f).arrayBuffer()))
      choose({type,name:f.name,source:s.fastBooks?f:bytes})
    },{refresh:false})
  }
  function send(){
    if(!pick||slot===undefined)return
    const {source,type}=pick
    if(source instanceof Uint8Array)s.putFiles(async()=>[{t:type,i:slot,bytes:source}],[],()=>choose(undefined))
    else if(s.fastBooks)s.putBook(type,slot,source,()=>choose(undefined))
    else choose(undefined)
  }
  function inspect(entry:BookEntry){
    if(!list?.jackets)return
    if(cover?.entry===entry){setCover(undefined);return}
    const cached=jackets.get(entry)
    if(cached){setCover({entry,info:cached});return}
    run('从卡片读取封面',async(signal,progress)=>{
      const info=await dev.jacket(list,entry,progress,signal)
      remember(previous=>new Map(previous).set(entry,info))
      setCover({entry,info})
    },{refresh:false,cancel:true})
  }
  function onCard(entry:BookEntry){
    if(!list?.jackets)return
    run('在卡片显示封面',async()=>{
      await dev.showJacket(list,entry.index)
      setPicture(undefined)
    })
  }
  function open(row:BookEntry){
    if(!list)return
    run('卡片正在解析和分页',async()=>{
      if(list.catalog)await dev.openBook(list,row.index)
      else await dev.action(19,(row.type-10)*8+row.slot)
      setPicture(undefined)
      s.reload()
    })
  }
  const ready=!s.blocked&&!loading
  const reading=a.view===3&&a.page===3&&a.bookPages>0
  return <>
    <Box heading="我的书架" kicker={list?'TF  /  '+list.books+' 本':'TF'} action={s.refetch}>
      {s.state||(error?<div className="warn">{error}</div>:loading?<p>正在读取书架…</p>:rows.length?
        <div className="files">
          {rows.map(row=>{
            const managed=row.slot!==255, ext=row.type===2?'TXT':suffixes[row.type-10]
            const active=reading&&row.index+1===a.bookChoice
            const thumb=jackets.get(row),title=thumb?.title||row.title||ext
            const canInspect=list?.jackets&&!previewing
            return <div key={row.type+'-'+row.slot+'-'+row.index} className="stored shelfRow">
              {canInspect&&<button className="jacketKey" type="button"
                title="预览封面" disabled={!ready} aria-label={`预览《${title}》封面`}
                aria-expanded={row===cover?.entry} onClick={()=>inspect(row)}>
                {thumb?.art?<BitmapView art={thumb.art} alt="书封缩略图"/>:
                  <><b>{String(row.index+1).padStart(2,'0')}</b><span>{thumb?'无图':'封面'}</span></>}
              </button>}
              <button className="entry" disabled={!ready||previewing||active} onClick={()=>open(row)} title={title}>
                {!canInspect&&<BookOpen/>}<span>{title}{!thumb&&row.clipped?'…':''}
                {thumb?.author&&<small>{thumb.author}</small>}
                <small>{active?'正在读  ·  ':''}{ext}{row.size?'  /  '+humanSize(row.size):''}
                  {!managed?'  /  读卡器导入':''}</small></span>
              </button>
              {managed&&(row.size>LIMIT[row.type]?<small>请用读卡器拷出或移除</small>:s.tools(row.type,row.slot))}
            </div>
          })}
        </div>:previewing&&list?.books===0?<Story/>:<div className="empty"><BookOpen/>{list?.books?'请在卡片上浏览书架':'还没有书'}<small>原书可以直接复制到 TF 卡。</small></div>)}
      {cover&&rows.includes(cover.entry)&&!s.state&&<section ref={preview} className="jacketPanel" aria-label="封面预览">
        <div className="jacketMat">
          {cover.info.art?<BitmapView art={cover.info.art} alt={cover.info.title+'的封面'}/>:
            <div className="flex min-h-28 flex-col items-center justify-center gap-2 text-xs"><BookOpen/>无内嵌封面</div>}
        </div>
        <div className="min-w-0 flex-1">
          <div className="flex items-start justify-between gap-1">
            <h3 className="min-w-0 text-lg font-bold wrap-anywhere">{cover.info.title}</h3>
            <button className="btn btn-ghost btn-sm btn-square" aria-label="关闭封面" onClick={()=>setCover(undefined)}><X/></button>
          </div>
          {cover.info.author&&<div className="text-sm opacity-70 wrap-anywhere">{cover.info.author}</div>}
          <div className="mt-2 font-mono text-xs">{cover.entry.type===2?'TXT':suffixes[cover.entry.type-10]} · {humanSize(cover.entry.size)}</div>
          <div className="actions">
            <button className="btn btn-sm" disabled={!ready} onClick={()=>onCard(cover.entry)}><Monitor/>在卡片看封面</button>
            <button className="btn btn-sm btn-primary" disabled={!ready||reading&&cover.entry.index+1===a.bookChoice}
              onClick={()=>open(cover.entry)}><BookOpen/>阅读</button>
          </div>
        </div>
      </section>}
      {list?.catalog&&list.books>group&&<div className="actions">
        <button className="btn btn-sm" disabled={!start||!ready} onClick={()=>setPage(start/group-1)}><ChevronLeft/>上一组</button>
        <span>{start/group+1} / {Math.ceil(list.books/group)}</span>
        <button className="btn btn-sm" disabled={start+group>=list.books||!ready} onClick={()=>setPage(start/group+1)}>下一组<ChevronRight/></button>
      </div>}
      {list?.cut&&<div className="warn">书架只列出部分书籍。请检查 TF 卡，最多显示 128 本。</div>}
      {reading&&<><Row name="当前页">{a.bookPage} / {a.bookPages}</Row>
        {!!a.chapters&&<Row name="章节">{a.chapters}</Row>}
        <progress className="progress" value={a.bookPage} max={a.bookPages}/></>}
      {a.grayCover&&<div className="my-4">
        <Row name="卡片书封">{proofModes[a.bookGray]}{a.bookGray&&!a.grayShown?' · 上一帧黑白':''}</Row>
        {a.panelSettings?<a className="link text-sm" href="#settings">更改默认图片</a>:<>
        <div className="mt-2 grid grid-cols-3 gap-1" role="group" aria-label="书封灰阶">
          {grayModes.map((label,i)=><button key={i} type="button" disabled={!!busy}
            className={'btn btn-sm min-h-10 px-1 '+(i===a.bookGray?'btn-neutral':'btn-outline')}
            aria-pressed={i===a.bookGray} onClick={()=>action(23,i)}>{label}</button>)}
        </div>
        <p className="mt-2 text-sm">灰阶封面会全刷。目录与正文仍用黑白显示。</p>
        </>}
        {a.can16&&!previewing&&a.bookGray!==3&&<button className="btn btn-outline btn-sm mt-3 min-h-10"
          disabled={!!busy||!a.usb} onClick={trial16}>{a.usb?'封面试一次 16 灰':'16 灰需要 USB 供电'}</button>}
      </div>}
      {previewing?<p>连接卡片后可按需读取封面，点书名直接在卡片上阅读。</p>:
      <div className="actions">
        {reading&&<><button className="btn" disabled={!!busy||a.bookPage<=1} onClick={()=>action(12)}>上一页</button>
          <button className="btn" disabled={!!busy||a.bookPage>=a.bookPages} onClick={()=>action(13)}>下一页</button></>}
        {a.page===3?<button className="btn" disabled={!!busy} onClick={()=>action(0)}>回到主页</button>:
        <button className="btn btn-neutral" disabled={!ready||!list?.books} onClick={async()=>{await action(15);s.reload()}}><BookOpen/>在卡片上打开</button>}
      </div>}
    </Box>
    <div className="stack">
      <Box heading="导入原书" kicker="EPUB  /  MOBI  /  AZW3">
        <Choose accept={accepts} disabled={!!busy} pick={load}>{pick?.name||'选择或拖入一本书'}<small>{pick?humanSize(pick.source instanceof Uint8Array?pick.source.length:pick.source.size):s.fastBooks?'分块传输 · 每本最多 512 MiB':'此入口每本最多传 4 MiB'}</small></Choose>
        {pick&&list&&(slot===undefined?<p className="warn">该格式的 8 个位置均已占用，请用读卡器导入。</p>:
          <Row name="新文件">{fileName(pick.type,slot)}</Row>)}
        {s.fastBooks&&<p>每 256 KiB 写卡校验一次。取消会等当前分块结束，未传完的书不会加入书架。</p>}
        <p>也支持 AZW、PRC、PalmDOC、HTML、FB2、DOCX、MD 和 TXT。请使用无加密的文字书。</p>
        <button className="btn btn-primary" disabled={!pick||!ready||!s.writable||slot===undefined||list?.cut||!list||list.books>=128}
          onClick={send}>
          <Upload/>{previewing?'添加到预览':s.fastBooks?'快传到书架':'添加到书架'}</button>
      </Box>
      <Box heading="读卡器导入" action={<HardDrive/>}>
        <p>大文件建议直接复制到 TF 卡根目录或 BOOKS 文件夹，保留原文件名。装回卡片后进入电子书，按中键打开书架。</p>
        <Row name="原书 · 固件 4.0.15 起">≤ 512 MiB</Row>
        <Row name="长篇分段阅读">UTF-8 TXT、MD、EPUB</Row>
        <p>Android、Windows 和网页蓝牙快传需要 4.0.15 及以上固件。EPUB 单章 XHTML 最多 4 MiB，MOBI、AZW3 等格式提取后的正文最多 4 MiB。</p>
        <p>支持封面和文字正文，暂不排版内页插图和扫描页。手动拷入的书请用读卡器管理。</p>
      </Box>
    </div>
  </>
}
