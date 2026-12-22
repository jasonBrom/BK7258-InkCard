import {useEffect,useRef,useState} from 'react'
import {ArrowDownToLine,ArrowRight,BookOpen,ChevronLeft,ChevronRight,Eye,Gamepad2,Images,Monitor,RotateCcw,Upload} from 'lucide-react'
import {Books} from './Books'
import {Box,Choose,HomeCheck,InfoLink,Row} from './ui'
import {fileName,u16,check,Type,decoder,LIMIT} from './protocol'
import {useCard,errorText} from './session'
import {drawBits,humanSize,picture,makeJacket,makePhoto,validate} from './media'
import {occupied,useStorage,firstFree,Storage} from './storage'
import {png} from './panel'
import {apply,Game,readGame} from './game'
import {save} from './desktop'
import gameURL from '../../examples/lights/G00.IGP?url'
type Bitmap=Awaited<ReturnType<typeof picture>>
const accept='image/bmp,image/png,image/webp,image/jpeg'
export function BitmapView({art}:{art:Bitmap}){
  const ref=useRef<HTMLCanvasElement>(null)
  useEffect(()=>{drawBits(ref.current!,art.pixels,art.w,art.h)},[art])
  return <canvas ref={ref} aria-label="转换后的黑白图片" className="art"/>
}
function Slot({t,ids,value,onSelect}:{t:1|4,ids:number[],value:number,onSelect:(i:number)=>void}){
  return <label>目标槽位<select className="select" value={value} onChange={e=>onSelect(+e.target.value)}>
    {Array.from({length:t===1?100:16},(_,i)=><option key={i} value={i}>{fileName(t,i)}{ids.includes(i)?' · 将替换':' · 空闲'}</option>)}
  </select></label>
}
function GamePad({game:g}:{game:Game}){
  const [level,choose]=useState(0)
  const target=g.levels[level]
  const [state,move]=useState({cells:target.initial,cursor:target.cursor,n:0})
  const won=state.cells===target.goal
  const shift=(d:number)=>{if(!won)move(s=>({...s,cursor:(s.cursor+g.w*g.h+d)%(g.w*g.h)}))}
  const reset=(k:number)=>{choose(k);move({cells:g.levels[k].initial,cursor:g.levels[k].cursor,n:0})}
  const play=(cursor:number)=>{if(!won)move(s=>({cells:apply(g,s.cells,cursor),cursor,n:s.n+1}))}
  return <div className="playArea" tabIndex={0} onKeyDown={e=>{
    if(e.target!==e.currentTarget)return
    if(['ArrowUp','ArrowDown','Enter',' '].includes(e.key))e.preventDefault()
    if(e.key==='ArrowUp'||e.key==='ArrowDown')shift(e.key==='ArrowUp'?-1:1)
    if(e.key==='Enter'||e.key===' ')won?reset((level+1)%g.levels.length):play(state.cursor)
  }}>
    <div className="flexline"><h3>{g.title}</h3><span className="mono">{level+1} / {g.levels.length}</span></div>
    <div className="gameGrid" style={{gridTemplateColumns:'repeat('+g.w+',1fr)'}}>
      {Array.from({length:g.w*g.h},(_,i)=><button key={i} className={i===state.cursor?'cursor':''} aria-label={'格子 '+(i+1)}
        disabled={won} onClick={()=>play(i)} aria-pressed={!!(state.cells&(1<<i))}/>)}
    </div>
    <div className="flexline"><span>{won?'已过关':target.goal===0?'目标 · 全部熄灭':'目标 · '+target.goal.toString(2).padStart(g.w*g.h,'0').split('').reverse().join('')}</span><span>{state.n} 步</span></div>
    <div className="inlineSet">
      <button className="btn btn-square" onClick={()=>shift(-1)} aria-label="上一格" disabled={won}><ChevronLeft/></button>
      <button className="btn btn-primary" onClick={()=>won?reset((level+1)%g.levels.length):play(state.cursor)}>{won?'下一关':'中键'}</button>
      <button className="btn btn-square" onClick={()=>shift(1)} aria-label="下一格" disabled={won}><ChevronRight/></button>
      <button className="btn btn-square" onClick={()=>reset(level)} aria-label="重来"><RotateCcw/></button>
    </div>
  </div>
}
function Gallery({store:s}:{store:Storage}){
  const {dev,action,run,busy,setPicture,previewing,a,notice}=useCard()
  const [source,select]=useState<File>(),[art,preview]=useState<Bitmap>()
  const [slot,choose]=useState<number>()
  const [fit,crop]=useState<'fit'|'fill'>('fit')
  const [contrast,tone]=useState(1)
  const [mode,dots]=useState<'solid'|'dither'>('dither')
  const [loading,converting]=useState(false)
  const ids=s.files?.photos||[],index=slot??firstFree(ids,100)
  useEffect(()=>{
    if(!source)return
    let ok=true
    preview(undefined);converting(true)
    const timer=setTimeout(()=>picture(source,false,fit,contrast,mode).then(v=>{if(ok)preview(v)})
      .catch(e=>{if(ok){notice(errorText(e),'err');select(undefined)}}).finally(()=>{if(ok)converting(false)}),80)
    return ()=>{clearTimeout(timer);ok=false}
  },[source,fit,contrast,mode])
  function read(i:number,display=false){
    run('正在读取图片',async(signal,p)=>{
      const b=validate(1,await dev.transfer(1,i,null,p,signal))
      const item={pixels:b.subarray(12),w:480,h:800}
      if(display){
        const c=document.createElement('canvas')
        drawBits(c,item.pixels,item.w,item.h)
        await dev.action(11,i)
        setPicture({url:c.toDataURL(),index:2+ids.indexOf(i),epoch:a.epoch})
        return '已切换到指定图片，可在总览查看示意'
      }
      select(undefined);choose(i);preview(item);converting(false)
      return '已读取 '+fileName(1,i)
    },{cancel:true})
  }
  return <>
    <Box heading="相片处理" kicker="480 × 800 · 1 BIT">
      <div className="editor">
        <div className="previewWell">
          {art?<BitmapView art={art}/>:<div><Images/>{loading?'正在转换':'选择相片后预览'}</div>}
        </div>
        <div className="stack">
          <Choose accept={accept} pick={select} disabled={!!busy}>{source?.name||'选择或拖入照片'}<small>PNG / JPG / WebP / BMP</small></Choose>
          <label>适配方式<select className="select" disabled={!source} value={fit} onChange={e=>crop(e.target.value as typeof fit)}><option value="fit">完整显示 · 留白</option><option value="fill">铺满屏幕 · 居中裁切</option></select></label>
          <label>黑白转换<select className="select" disabled={!source} value={mode} onChange={e=>dots(e.target.value as typeof mode)}><option value="dither">误差扩散 · 适合照片</option><option value="solid">硬边黑白 · 适合线稿</option></select></label>
          <label><span className="flexline">对比度 <b>{Math.round(contrast*100)}%</b></span><input type="range" className="range range-xs" aria-label="对比度" min=".5" max="2" step=".05" value={contrast} disabled={!source} onChange={e=>tone(+e.target.value)}/></label>
          <Slot t={1} ids={ids} value={index} onSelect={choose}/>
        </div>
      </div>
      <div className="actions">
        <button className="btn" disabled={!art||!!busy||loading} onClick={()=>run('保存本机文件',async()=>save(fileName(1,index),makePhoto(art!.pixels)),{refresh:false})}><ArrowDownToLine/>保存 BIN</button>
        <button className="btn btn-primary" disabled={!art||loading||s.blocked||!s.home} onClick={()=>s.putFiles(async()=>[{t:1,i:index,bytes:makePhoto(art!.pixels)}],ids.includes(index)?[fileName(1,index)]:[],()=>choose(undefined))}>
          <Upload/>{previewing?'预览写入':'写入相册'}</button>
      </div>
    </Box>
    <Box heading="TF 相册" kicker={ids.length+' / 100'} action={s.refetch}>
      {s.state||(!ids.length?<div className="empty"><Images/>还没有写入相片。<small>卡片自带的两张示例图不占 TF 槽位。</small></div>:
        <div className="files">{ids.map(i=><div className="stored" key={i}>
          <button className="entry" disabled={s.blocked} onClick={()=>read(i)}><Eye/>{fileName(1,i)}</button>
          <button className="btn btn-square btn-sm" aria-label={'切换到 '+fileName(1,i)} disabled={s.blocked} onClick={()=>read(i,true)}><Monitor/></button>
          {s.tools(1,i)}
        </div>)}</div>)}
      <div className="actions">
        <button className="btn" disabled={!!busy||a.page!==1||(!previewing&&a.view!==2)} onClick={()=>action(12)} aria-label="上一张"><ChevronLeft/></button>
        <button className="btn" disabled={!!busy||a.page!==1||(!previewing&&a.view!==2)} onClick={()=>action(13)} aria-label="下一张"><ChevronRight/></button>
        <button className="btn btn-neutral" disabled={!!busy} onClick={()=>action(1)}>打开相框<ArrowRight/></button>
      </div>
      <div className="preinstalled"><span className="quiet">内置示例 · 只读</span><div>{['gallery_orbit','08album'].map((k,j)=><figure key={k}><img src={png(k)} alt=""/><figcaption>{j?'雪线中继':'月环远望'}</figcaption></figure>)}</div></div>
      {!previewing&&<p>点照片旁的屏幕图标切换。看内置示例时，在卡片上按一次中键进入相册即可远程翻图。</p>}
    </Box>
  </>
}
function Reader({store:s}:{store:Storage}){
  const {a,previewing,action,busy,run,notice,dev}=useCard()
  const [book,open]=useState<Uint8Array>(),[art,draw]=useState<Bitmap>()
  const [title,name]=useState(''),[author,write]=useState(''),[file,fileNameOf]=useState('')
  const load=(f:File)=>run('检查文本编码',async()=>{
    check(f.size<=LIMIT[2],'文件大于 2 MiB，请分卷后再试')
    const raw=validate(2,new Uint8Array(await f.arrayBuffer()))
    open(raw);fileNameOf(f.name);name(f.name.replace(/\.txt$/i,''));write('');draw(undefined)
  },{refresh:false})
  const list=s.files
  const reading=a.view===3&&a.page===3&&a.bookPages>0&&(!list?.catalog||a.bookChoice===1)
  function readText(){
    if(previewing){notice('正文可在左侧「检查正文开头」预览');return}
    if(!list?.catalog){action(15);return}
    run('正在打开 BOOK.TXT',async()=>{
      // The legacy text, when present, is always the first entry. Check
      // the revision and type before opening it, even if another book is active.
      const [first]=await dev.shelf(list,0)
      check(first?.type===2&&first.slot===0,'书架已变化，请刷新后重试')
      await dev.openBook(list,first.index)
      s.reload()
    })
  }
  const jacket=()=>makeJacket(book!,title,author,art)
  const replace=([2,3] as Type[]).filter(t=>occupied(s.files,t)).map(t=>fileName(t))
  function readCover(){
    run('核对书封',async(signal,p)=>{
      const b=validate(3,await dev.transfer(3,0,null,p,signal))
      name(decoder.decode(b.subarray(28,28+b[24])))
      write(decoder.decode(b.subarray(28+b[24],28+b[24]+b[25])))
      const w=u16(b,20),h=u16(b,22)
      draw(w?{w,h,pixels:b.subarray(28+b[24]+b[25])}:undefined)
      return '已读取书封信息'
    },{cancel:true})
  }
  return <>
    <Box heading="导入电子书" kicker="UTF-8 · TXT">
      <Choose accept=".txt,text/plain" disabled={!!busy} pick={load}>{file||'选择电子书'}<small>{book?humanSize(book.length):'纯文本 · 最大 2 MiB'}</small></Choose>
      <div className="editor book">
        <div className="previewWell"><div className="jacket">
          {art?<BitmapView art={art}/>:<BookOpen/>}<strong>{title||'书名'}</strong><small>{author}</small>
        </div></div>
        <div className="stack">
          <label>书名<input className="input" value={title} placeholder="从文件名读取" onChange={e=>name(e.target.value)}/></label>
          <label>作者<input className="input" placeholder="可选" value={author} onChange={e=>write(e.target.value)}/></label>
          <Choose accept={accept} disabled={!!busy} pick={f=>run('处理封面',async()=>draw(await picture(f,true)),{refresh:false})}>选择封面<small>按比例缩放 · 不裁切</small></Choose>
          {art&&<button className="textBtn" onClick={()=>draw(undefined)}>移除预览封面</button>}
        </div>
      </div>
      {book&&<details className="note"><summary>检查正文开头</summary><p className="excerpt">{decoder.decode(book).slice(0,350)}</p></details>}
      <div className="actions">
        <button className="btn" disabled={!book||!title||!!busy} onClick={()=>run('生成书封',async()=>save('BOOK.ICV',jacket()),{refresh:false})}><ArrowDownToLine/>保存书封</button>
        <button className="btn btn-primary" disabled={!book||!title.trim()||s.blocked||!s.home} onClick={()=>s.putFiles(async()=>[{t:2,bytes:book!},{t:3,bytes:jacket()}],replace)}><Upload/>{previewing?'预览写入':'写入书籍与封面'}</button>
      </div>
    </Box>
    <Box heading="自定义书封与正文" action={s.refetch}>
      {s.state||<>
        {!occupied(s.files,2)&&<div className="empty"><BookOpen/>尚未添加 BOOK.TXT{list?.originals&&<small>其他格式请在「原书与书架」中查看。</small>}</div>}
        {([2,3] as Type[]).map(t=>occupied(s.files,t)&&<div className="stored" key={t}>
          <div className="entry"><div>{fileName(t)}<small>{humanSize(s.files!.sizes[t])}</small></div></div>
          {t===3&&<button className="btn btn-square btn-sm" aria-label="预览书封" disabled={s.blocked||!!book} onClick={readCover}><Eye/></button>}
          {s.tools(t)}
        </div>)}
        <p>自定义书封模式使用固定的 BOOK.TXT。封面与正文校验值绑定，换书后旧封面会自动失效。</p>
        {reading&&<Row name="阅读进度">{a.bookPage} / {a.bookPages}</Row>}
        <div className="actions">
          {reading&&<><button className="btn" disabled={!!busy||a.bookPage<=1} onClick={()=>action(12)}>上一页</button>
          <button className="btn" disabled={!!busy||a.bookPage>=a.bookPages} onClick={()=>action(13)}>下一页</button></>}
          <button className="btn btn-neutral" disabled={s.blocked||!occupied(list,2)} onClick={readText}>阅读</button>
        </div>
      </>}
    </Box>
  </>
}
function Games({store:s}:{store:Storage}){
  const {dev,previewing,busy,run,action}=useCard()
  const [raw,choose]=useState<Uint8Array>(),[slot,select]=useState<number>()
  const [game,load]=useState<Game>()
  const ids=s.files?.games||[],i=slot??firstFree(ids,16)
  function test(b:Uint8Array){const g=readGame(b);choose(b);load(g)}
  return <>
    <Box heading="游戏工作台" kicker="IGP1" className="games">
      <p>游戏随 TF 卡安装，每个模块只有 256 字节。拨动选格，按中键落子，停下来思考时屏幕不用刷新。</p>
      <div className="editor">
        {game?<GamePad key={game.title+raw![4]} game={game}/>:<div className="empty"><Gamepad2/>载入一个模块试试</div>}
        <div className="stack">
          <Choose accept=".igp" pick={f=>run('校验模块',async()=>{
            check(f.size===256,'请选择 256 字节的 IGP 文件');test(new Uint8Array(await f.arrayBuffer()))
          },{refresh:false})} disabled={!!busy}>导入 .IGP</Choose>
          <button className="btn" disabled={!!busy} onClick={()=>run('读取示例',async()=>{
            const r=await fetch(gameURL);check(r.ok,'未能加载游戏模块');test(new Uint8Array(await r.arrayBuffer()))
          },{refresh:false})}>试玩「熄灯时刻」</button>
          <Slot t={4} ids={ids} value={i} onSelect={select}/>
          <InfoLink path="/blob/main/docs/games.md">模块开发指南</InfoLink>
          <InfoLink path="/blob/main/docs/game-prompt.md">给 AI 的开发提示词</InfoLink>
        </div>
      </div>
      <div className="actions">
        <button className="btn" disabled={!raw||!!busy} onClick={()=>run('导出游戏模块',async()=>save(fileName(4,i),raw!),{refresh:false})}>保存 IGP</button>
        <button className="btn btn-primary" disabled={!raw||s.blocked||!s.home} onClick={()=>s.putFiles(async()=>[{t:4,i,bytes:raw!}],ids.includes(i)?[fileName(4,i)]:[],()=>select(undefined))}>
          <Upload/>{previewing?'预览安装':'安装到卡片'}</button>
      </div>
    </Box>
    <Box heading="已安装模块" kicker={ids.length+' / 16'} action={s.refetch}>
      {s.state||(!ids.length?<div className="empty"><Gamepad2/>还没有安装游戏</div>:ids.map(k=><div className="stored" key={k}>
        <button className="entry" disabled={s.blocked} onClick={()=>run('读取游戏模块',async(signal,p)=>{
          test(await dev.transfer(4,k,null,p,signal));select(k)
        })}><Eye/>{fileName(4,k)}</button>{s.tools(4,k)}
      </div>))}
      <p>卡片上从「功能 → 游戏」进入。游戏不会出现在主页的翻页序列里。</p>
      {!previewing&&<div className="actions"><button className="btn btn-neutral" disabled={!!busy} onClick={()=>action(6)}>打开游戏库<ArrowRight/></button></div>}
    </Box>
  </>
}
export function Library({mode}:{mode:number}){
  const s=useStorage()
  const [legacy,select]=useState(false)
  const original=mode===2&&!!s.files?.originals
  const View=mode===1?Gallery:mode===2?(original&&!legacy?Books:Reader):Games
  return <><HomeCheck/>
    {original&&<div className="join mb-4" role="group" aria-label="书籍导入模式">
      <button aria-pressed={!legacy} className={'btn join-item'+(!legacy?' btn-neutral':'')} onClick={()=>select(false)}>原书与书架</button>
      <button aria-pressed={legacy} className={'btn join-item'+(legacy?' btn-neutral':'')} onClick={()=>select(true)}>TXT 自定义书封</button>
    </div>}
    <div className="split"><View store={s}/></div></>
}
