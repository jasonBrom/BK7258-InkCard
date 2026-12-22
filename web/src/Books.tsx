import {useEffect,useState} from 'react'
import {BookOpen,ChevronLeft,ChevronRight,HardDrive,Upload} from 'lucide-react'
import {Box,Choose,Row} from './ui'
import {useCard,errorText} from './session'
import {BookEntry,check,fileName,isOriginal,LIMIT,Original,originalType,suffixes} from './protocol'
import {humanSize,validate} from './media'
import {Storage} from './storage'

const accepts=suffixes.map(s=>'.'+s.toLowerCase()).concat('.htm','.xhtml','.prc','.markdown').join(',')
type Pick={type:Original,name:string,bytes:Uint8Array}
const group=6
export function Books({store:s}:{store:Storage}){
  const {a,dev,previewing,busy,run,action,setPicture}=useCard()
  const [pick,choose]=useState<Pick>()
  const [rows,show]=useState<BookEntry[]>([]),[error,fail]=useState('')
  const [page,setPage]=useState(0),[loading,wait]=useState(false)
  const list=s.files
  const start=Math.min(page,Math.max(0,Math.ceil((list?.books||0)/group)-1))*group
  const reserved=pick&&list?.slots[pick.type-10]
  const slot=reserved?Array.from({length:8},(_,i)=>i).find(i=>!reserved.includes(i)):undefined
  useEffect(()=>{
    let live=true
    fail('');show([]);wait(false)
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

  function load(f:File){
    choose(undefined)
    run('检查原书',async()=>{
      const type=originalType(f.name)
      check(type,'请选择 EPUB、MOBI、AZW3 或下方列出的电子书')
      check(f.size<=LIMIT[type],'超过 4 MiB，请用读卡器将原书复制到 TF 卡的 BOOKS 目录')
      choose({type,name:f.name,bytes:validate(type,new Uint8Array(await f.arrayBuffer()))})
    },{refresh:false})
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
            return <div key={row.type+'-'+row.slot+'-'+row.index} className="stored">
              <button className="entry" disabled={!ready||previewing||active} onClick={()=>open(row)}>
                <BookOpen/><span>{row.title||ext}{row.clipped?'…':''}
                <small>{active?'正在读  ·  ':''}{ext}{row.size?'  /  '+humanSize(row.size):''}
                  {!managed?'  /  读卡器导入':''}</small></span>
              </button>
              {managed&&s.tools(row.type,row.slot)}
            </div>
          })}
        </div>:<div className="empty"><BookOpen/>{list?.books?'请在卡片上浏览书架':'还没有书'}<small>原书可以直接复制到 TF 卡。</small></div>)}
      {list?.catalog&&list.books>group&&<div className="actions">
        <button className="btn btn-sm" disabled={!start||!ready} onClick={()=>setPage(start/group-1)}><ChevronLeft/>上一组</button>
        <span>{start/group+1} / {Math.ceil(list.books/group)}</span>
        <button className="btn btn-sm" disabled={start+group>=list.books||!ready} onClick={()=>setPage(start/group+1)}>下一组<ChevronRight/></button>
      </div>}
      {list?.cut&&<div className="warn">书架只列出部分书籍。请检查 TF 卡，最多显示 128 本。</div>}
      {reading&&<><Row name="当前页">{a.bookPage} / {a.bookPages}</Row>
        {!!a.chapters&&<Row name="章节">{a.chapters}</Row>}
        <progress className="progress" value={a.bookPage} max={a.bookPages}/></>}
      {previewing?<p>预览只演示书架管理。连接卡片后点书名阅读。</p>:
      <div className="actions">
        {reading&&<><button className="btn" disabled={!!busy||a.bookPage<=1} onClick={()=>action(12)}>上一页</button>
          <button className="btn" disabled={!!busy||a.bookPage>=a.bookPages} onClick={()=>action(13)}>下一页</button></>}
        {a.page===3?<button className="btn" disabled={!!busy} onClick={()=>action(0)}>回到主页</button>:
        <button className="btn btn-neutral" disabled={!ready||!list?.books} onClick={async()=>{await action(15);s.reload()}}><BookOpen/>在卡片上打开</button>}
      </div>}
    </Box>
    <div className="stack">
      <Box heading="导入原书" kicker="EPUB  /  MOBI  /  AZW3">
        <Choose accept={accepts} disabled={!!busy} pick={load}>{pick?.name||'选择或拖入一本书'}<small>{pick?humanSize(pick.bytes.length):'单本最大 4 MiB'}</small></Choose>
        {pick&&list&&(slot===undefined?<p className="warn">该格式的 8 个位置均已占用，请用读卡器导入。</p>:
          <Row name="新文件">{fileName(pick.type,slot)}</Row>)}
        <p>也支持 AZW、PRC、PalmDOC、HTML、FB2、DOCX、MD 和 TXT。请使用无加密的文字书。</p>
        <button className="btn btn-primary" disabled={!pick||!ready||!s.home||slot===undefined||list?.cut||!list||list.books>=128}
          onClick={()=>pick&&isOriginal(pick.type)&&slot!==undefined&&s.putFiles(async()=>[{t:pick.type,i:slot,bytes:pick.bytes}],[],()=>choose(undefined))}>
          <Upload/>{previewing?'添加到预览':'添加到书架'}</button>
      </Box>
      <Box heading="读卡器导入" action={<HardDrive/>}>
        <p>大文件建议直接复制到 TF 卡根目录或 BOOKS 文件夹，保留原文件名。装回卡片后进入电子书，按中键打开书架。</p>
        <Row name="单个原文件">≤ 128 MiB</Row><Row name="解析后 UTF-8 正文">≤ 4 MiB</Row>
        <p>仅读取正文，插图、复杂版式和扫描版不适用。手动拷入的书请用读卡器管理。</p>
      </Box>
    </div>
  </>
}
