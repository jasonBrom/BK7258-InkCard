import {useEffect,useMemo,useState,useRef} from 'react'
import {ArrowDownToLine,ArrowRight,BookOpen,ChevronLeft,ChevronRight,Eye,Gamepad2,Images,LayoutGrid,Maximize2,Monitor,RotateCcw,Upload} from 'lucide-react'
import {FrameOptions} from './DisplayOptions'
import {Books} from './Books'
import {BitmapView} from './BitmapView'
import {Box,Choose,HomeCheck,InfoLink,Popup,Row} from './ui'
import {fileName,u16,check,Type,decoder,LIMIT} from './protocol'
import {useCard,errorText} from './session'
import {makePrint,readPrint,reprint,raster,methods,papers,styles,grayModes,proofModes,grayProof,type Method} from './print'
import {drawBits,humanSize,picture,makeJacket,makePhoto,validate} from './media'
import {occupied,useStorage,firstFree,Storage} from './storage'
import {png} from './panel'
import {apply,Game,readGame,type Lights} from './game'
import {RidgePad} from './RidgePad'
import summitURL from '../../examples/summit/G01.IGP?url'
import {native,save} from './desktop'
import sampleURL from '../../examples/frame/ridgeline.png'
import gameURL from '../../examples/lights/G00.IGP?url'
type Bitmap=Awaited<ReturnType<typeof picture>>
const accept='image/bmp,image/png,image/webp,image/jpeg'
function Slot({t,ids,value,onSelect}:{t:1|4,ids:number[],value:number,onSelect:(i:number)=>void}){
  return <label>保存位置<select className="select" value={value} onChange={e=>onSelect(+e.target.value)}>
    {Array.from({length:t===1?100:16},(_,i)=><option key={i} value={i}>{fileName(t,i)}{ids.includes(i)?' · 将替换':' · 空闲'}</option>)}
  </select></label>
}
function GamePad({game:g}:{game:Lights}){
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
// Work from the same quantised source as the selected export. Keep the
// four 48 kB previews only while the comparison is open.
function PrintProof({tones,current,pick,close}:{
  tones:Uint8Array,current:Method,pick:(m:Method)=>void,close:()=>void
}){
  const arts=useMemo(()=>methods.map(mode=>({w:480,h:800,pixels:raster(tones,480,800,mode)})),[tones])
  return <Popup wide title="四种黑白效果" close={close}>
    <p className="text-sm text-base-content/75">同一张照片，同一组取景和对比度。选择一幅返回编辑器。</p>
    <div className="proofGrid">
      {methods.map((m,i)=><button key={m} type="button" aria-label={'选用'+papers[i+1]} aria-pressed={current===m}
        onClick={()=>pick(m)}>
        <BitmapView art={arts[i]} alt={papers[i+1]+'预览'}/>
        <span><b>0{i+1}</b>{papers[i+1]}</span>
      </button>)}
    </div>
  </Popup>
}

// Keep this display-only control local to the modal. No setting, transport
// or export should pick up the gray preview buffer.
function EnlargedPrint({art}:{art:Bitmap}){
  const [level,choose]=useState(0)
  const canPreview=!!art.tones&&!!art.method
  const shown=useMemo(()=>canPreview&&level&&art.tones?
    {w:art.w,h:art.h,pixels:grayProof(art.tones,level)}:art,[art,level,canPreview])
  return <>
    {canPreview&&<div className="mt-3 grid grid-cols-2 sm:grid-cols-4 gap-1" role="group" aria-label="本地灰阶预览">
      {proofModes.map((label,i)=><button type="button" key={i} aria-pressed={level===i}
        className={'btn btn-sm min-h-10 px-1 '+(level===i?'btn-neutral':'btn-outline')}
        onClick={()=>choose(i)}>{label}</button>)}
    </div>}
    <div className="mt-3 grid place-items-center bg-base-200 p-2 zoomPaper">
      <BitmapView art={shown} alt={'放大的'+proofModes[canPreview?level:0]+'相片'}/>
    </div>
    {canPreview&&<p className="mt-3 text-sm">{level===3?'本机模拟 16 级亮度，卡片实际能区分的层次需看实屏。':'满屏预览，切换只影响本窗口。四灰在卡片上需要全刷，实际灰度以屏幕为准。'}</p>}
  </>
}
function Gallery({store:s}:{store:Storage}){
  const {dev,action,trial16,run,busy,setPicture,previewing,a,notice}=useCard()
  const [source,select]=useState<File|(Bitmap&{name:string})>(),[art,preview]=useState<Bitmap>()
  const readyImage=source instanceof File
  const adjustable=readyImage||!!source?.tones
  const [zoom,enlarge]=useState(false),[proof,compare]=useState(false)
  const [demo,isDemo]=useState(false)
  const chosen=useRef(false)
  const [slot,choose]=useState<number>()
  const [fit,crop]=useState<'fit'|'fill'>('fit')
  const [contrast,tone]=useState(1)
  const [mode,dots]=useState<Method>('dither')
  const [editable,keep]=useState(true)
  const packed=editable&&a.canPrint&&(!source||adjustable)
  const [frame,changeFrame]=useState(a.frameStyle)
  const [toneChoice,chooseTone]=useState(a.frameTone)
  const [gray,chooseGray]=useState(a.frameGray===3?0:a.frameGray)
  useEffect(()=>{
    changeFrame(a.frameStyle);chooseTone(a.frameTone);if(a.frameGray!==3)chooseGray(a.frameGray)
  },[dev,a.frameStyle,a.frameTone,a.frameGray,a.canGray])
  const printReady=a.page===1&&[0,2,41].includes(a.view)
  function openMaster(item:Bitmap,name:string){
    chosen.current=true;isDemo(false);tone(1);crop('fit')
    keep(!!item.tones);dots(item.method??'dither')
    select({...item,name})
  }
  function importMaster(f:File){
    chosen.current=true
    if(!/\.bin$/i.test(f.name)){isDemo(false);select(f);return}
    run('正在校验黑白相片',async()=>{
      check(f.size===48012||f.size===192016,'仅支持 480 × 800 的 BKG1 或 BKG4 文件')
      const item=readPrint(new Uint8Array(await f.arrayBuffer()))
      openMaster(item,f.name)
      return '已在本机打开 '+f.name
    },{refresh:false})
  }
  function exportPrint(){
    check(art,'请先选取图片')
    return art.tones&&art.method&&a.canPrint?makePrint(art.tones,art.method):makePhoto(art.pixels)
  }
  const [loading,converting]=useState(false)
  const ids=s.files?.photos||[],index=slot??firstFree(ids,100)
  useEffect(()=>{
    let live=previewing&&!chosen.current
    if(live)fetch(sampleURL).then(r=>{
      check(r.ok,'无法打开相框示例')
      return r.blob()
    }).then(b=>{
      if(live&&!chosen.current){isDemo(true);select(new File([b],'越过雪线.png',{type:'image/png'}))}
    }).catch(e=>{if(live&&!chosen.current)notice(errorText(e),'err')})
    return ()=>{live=false}
  },[previewing])
  useEffect(()=>{
    if(!source){converting(false);return}
    let ok=true
    converting(true)
    const develop=async()=>source instanceof File?picture(source,false,fit,contrast,mode,packed)
      :reprint(source,contrast,mode,packed)
    const timer=setTimeout(()=>develop().then(v=>{if(ok)preview(v)})
      .catch(e=>{if(ok){notice(errorText(e),'err');select(undefined);preview(undefined);isDemo(false)}}).finally(()=>{if(ok)converting(false)}),80)
    return ()=>{clearTimeout(timer);ok=false}
  },[source,fit,contrast,mode,packed])
  function read(i:number,display=false){
    run('正在读取图片',async(signal,p)=>{
      const b=validate(1,await dev.transfer(1,i,null,p,signal))
      const item=readPrint(b,display?methods[a.frameTone-1]:undefined)
      if(display){
        const c=document.createElement('canvas')
        drawBits(c,a.frameGray&&a.frameGray<3&&item.tones?grayProof(item.tones,a.frameGray):item.pixels,item.w,item.h)
        await dev.action(11,i)
        if(a.frameStyle===0)setPicture({url:c.toDataURL(),index:2+ids.indexOf(i),epoch:a.epoch})
        return '已切换到指定图片，可在总览查看示意'
      }
      openMaster(item,fileName(1,i));choose(i)
      return '已读取 '+fileName(1,i)
    },{cancel:true})
  }
  return <>
    <Box heading="相片处理" kicker={packed?`480 × 800 · BKG4`:`480 × 800 · BKG1`}>
      <div className="editor">
        <div className="previewWell relative" aria-busy={loading}>
          {art?<button type="button" aria-label="放大相片预览" className="relative grid w-full cursor-zoom-in place-items-center" onClick={()=>enlarge(true)}>
            <BitmapView art={art}/>
            <span className="absolute right-0 bottom-0 bg-neutral p-2 text-neutral-content"><Maximize2 size={16}/></span>
          </button>:<div><Images/>{loading?'正在转换':'选择相片后预览'}</div>}
          {demo&&<span className="absolute top-0 left-0 bg-primary px-2 py-1 font-mono text-xs font-bold text-primary-content">示例 / 越过雪线</span>}
        </div>
        {proof&&art?.tones&&<PrintProof tones={art.tones} current={mode}
          close={()=>compare(false)} pick={m=>{dots(m);compare(false)}}/>}
        {zoom&&art&&<Popup title={source?.name||'卡片相片'} close={()=>enlarge(false)}>
          <EnlargedPrint art={art}/>
        </Popup>}
        <div className="stack">
          <Choose accept={accept+',.bin'} pick={importMaster} disabled={!!busy}>{!demo&&source?.name||'选择或拖入照片'}<small>PNG / JPG / WebP / BMP / BIN</small></Choose>
          <label>适配方式<select className="select" disabled={!readyImage} value={fit} onChange={e=>crop(e.target.value as typeof fit)}><option value="fit">完整显示 · 留白</option><option value="fill">铺满屏幕 · 居中裁切</option></select></label>
          <label>黑白转换<select className="select select-sm min-h-10 w-full" disabled={!adjustable} value={mode} onChange={e=>dots(e.target.value as Method)}>
            <option value="dither">细腻扩散 · 照片</option>
            <option value="bayer">有序网点 · 海报</option>
            <option value="atkinson">柔和颗粒 · 插画</option>
            <option value="solid">黑白线稿 · 文字</option>
          </select></label>
          <label>存储方式<select className="select select-sm min-h-10 w-full" disabled={!adjustable||!a.canPrint} value={packed?'4':'1'} onChange={e=>keep(e.target.value==='4')}>
            <option value="4">可调效果 · BKG4 · 188 KiB</option><option value="1">固定黑白 · BKG1 · 47 KiB</option>
          </select></label>
          {!a.canPrint&&<small>这台卡片支持固定黑白，升级到 4.0.5 或更新版本可在卡片上换效果。</small>}
          <label><span className="flexline">对比度 <b>{Math.round(contrast*100)}%</b></span><input type="range" className="range range-sm range-neutral" aria-label="对比度" min=".5" max="2" step=".05" value={contrast} disabled={!adjustable} onChange={e=>tone(+e.target.value)}/></label>
          <Slot t={1} ids={ids} value={index} onSelect={choose}/>
        </div>
      </div>
      <div className="actions">
        <button type="button" className="btn" disabled={!art?.tones||!!busy||loading} onClick={()=>compare(true)}>
          <LayoutGrid/>对比效果
        </button>
        <button className="btn" disabled={!art||!!busy||loading} onClick={()=>run('保存本机文件',async()=>save(fileName(1,index),exportPrint()),{refresh:false})}><ArrowDownToLine/>保存 BIN</button>
        <button className="btn btn-primary" disabled={!art||loading||s.blocked||!s.writable} onClick={()=>s.putFiles(async()=>[{t:1,i:index,bytes:exportPrint()}],ids.includes(index)?[fileName(1,index)]:[],()=>choose(undefined))}>
          <Upload/>{previewing?'预览写入':'写入相册'}</button>
      </div>
    </Box>
    {a.canPrint&&<Box heading="卡片上的画框" kicker="FRAME / 04">
      {a.panelSettings?<FrameOptions/>:<>
      <div role="group" aria-label="版式" className="mb-4 grid grid-cols-4 gap-2">
        {styles.map((label,i)=><button key={i} disabled={!!busy} aria-pressed={frame===i}
          className={'group relative grid cursor-pointer justify-items-center gap-2 border p-1 pt-2 text-sm font-semibold transition-colors disabled:opacity-60 '+
            (frame===i?'border-neutral bg-primary text-primary-content':'border-base-300 bg-base-200 hover:border-neutral')}
          onClick={()=>changeFrame(i)}>
          <img width="480" height="800" className="h-auto w-4/5 max-w-20 object-contain border border-base-content/20" src={png(['08album','frame_matte','frame_print','frame_reverse'][i])} alt=""/>
          {label}
        </button>)}
      </div>
      {a.canGray&&<div className="mb-3 grid grid-cols-3 gap-1" role="group" aria-label="屏幕灰阶">
        {grayModes.map((label,i)=><button key={i} type="button" disabled={!!busy} aria-pressed={gray===i}
          className={'btn btn-sm min-h-10 px-1 '+(gray===i?'btn-neutral':'btn-outline')}
          onClick={()=>chooseGray(i)}>{label}</button>)}
      </div>}
      {!gray&&<label>卡片处理<select className="select select-sm mt-2 min-h-10 w-full" disabled={!!busy} value={toneChoice} onChange={e=>chooseTone(Number(e.target.value))}>
        {papers.map((label,i)=><option key={i} value={i}>{label}</option>)}
      </select></label>}
      <p className="mt-3 text-sm leading-6">{gray?
        (gray===1?'纯四灰适合插画和文字，渐变会分层。内置图和 BKG1 保留黑白。':
          '平滑四灰适合照片，渐变处保留细点。内置图和 BKG1 只平滑边缘。')+
        '使用 BKG4、JPG 或 PNG，应用时会全刷。':
        '切换效果适用于 BKG4 和 PHOTOS 目录里的 JPG、PNG。内置图和 BKG1 可换版式。应用后停止轮播，原文件保留。'}</p>
      <div className="mt-4 flex flex-wrap items-center justify-between gap-3">
        <span className="text-sm">当前　{styles[a.frameStyle]} / {a.frameGray?proofModes[a.frameGray]:papers[a.frameTone]}
          {a.view===2&&a.page===1&&!!a.frameGray&&!a.grayShown&&' · 上一帧黑白'}</span>
        {printReady?<button className="btn btn-sm btn-neutral min-h-10" disabled={!!busy} onClick={()=>gray&&a.canGray?action(23,16|(frame<<2)|gray):action(21,(frame<<4)|toneChoice)}><Monitor/>应用到画框</button>
          :<button className="btn btn-sm btn-neutral min-h-10" disabled={!!busy||a.running} onClick={()=>action(1)}>先打开相框<ArrowRight/></button>}
      </div>
      </>}
      {a.can16&&!previewing&&printReady&&a.photo>=2&&a.photo<a.photos&&a.frameGray!==3&&
        <div className="mt-3 flex flex-wrap items-center justify-between gap-2 border-t border-base-content/20 pt-3">
          <span className="text-sm">{a.usb?'仅当前照片 · 使用已应用的版式':'接上 USB 电源再试'}</span>
          <button className="btn btn-sm min-h-10 btn-outline" disabled={!!busy||!a.usb}
            onClick={trial16}>试一次 16 灰</button>
        </div>}
    </Box>}
    <Box heading="TF 相册" className="col-span-full" kicker={ids.length+' / 100'} action={s.refetch}>
      <div className="grid gap-6 md:grid-cols-[minmax(0,1.65fr)_minmax(300px,1fr)]">
        <div className="min-w-0">
      {s.state||(!ids.length?<div className="empty"><Images/>还没有写入相片。<small>卡片自带的两张示例图不占 TF 空间。</small></div>:
        <div className="files">{ids.map(i=><div className="stored" key={i}>
          <button className="entry" disabled={s.blocked} onClick={()=>read(i)}><Eye/>{fileName(1,i)}</button>
          <button className="btn btn-square btn-sm" aria-label={'切换到 '+fileName(1,i)} disabled={s.blocked} onClick={()=>read(i,true)}><Monitor/></button>
          {s.tools(1,i)}
        </div>)}</div>)}
          <p className="mt-3 text-sm leading-6">原图也可以直接复制到 TF 的 PHOTOS 文件夹，支持 JPG 和 PNG。这里列出通过客户端管理的 BIN 文件。</p>
        </div>
        <div className="min-w-0">
          <div className="actions mt-0! justify-start!">
        <button className="btn" disabled={!!busy||a.page!==1||(!previewing&&a.view!==2)} onClick={()=>action(12)} aria-label="上一张"><ChevronLeft/></button>
        <button className="btn" disabled={!!busy||a.page!==1||(!previewing&&a.view!==2)} onClick={()=>action(13)} aria-label="下一张"><ChevronRight/></button>
        {!a.canPrint&&<button className="btn btn-neutral" disabled={!!busy} onClick={()=>action(1)}>打开相框<ArrowRight/></button>}
      </div>
      <div className="preinstalled"><span className="quiet">内置示例 · 只读</span><div>{['gallery_orbit','08album'].map((k,j)=><figure key={k}><img className="h-auto object-contain" width="480" height="800" src={png(k)} alt=""/><figcaption>{j?'雪线中继':'月环远望'}</figcaption></figure>)}</div></div>
          {!previewing&&<p>点照片旁的屏幕图标切换。看内置示例时，在卡片上按一次中键进入相册即可远程翻图。</p>}
        </div>
      </div>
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
        <button className="btn btn-primary" disabled={!book||!title.trim()||s.blocked||!s.writable} onClick={()=>s.putFiles(async()=>[{t:2,bytes:book!},{t:3,bytes:jacket()}],replace)}><Upload/>{previewing?'预览写入':'写入书籍与封面'}</button>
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
  const {a,dev,previewing,busy,run,action}=useCard()
  const [raw,choose]=useState<Uint8Array>(),[slot,select]=useState<number>()
  const [game,load]=useState<Game>()
  const ids=s.files?.games||[],i=slot??firstFree(ids,16)
  const [revision,reset]=useState(0)
  const upgrade=game?.engine==='ridge'&&!a.canRidge&&!previewing
  function test(b:Uint8Array){
    const g=readGame(b)
    choose(b);load(g);reset(r=>r+1)
  }
  function example(url:string){
    run('读取示例',async()=>{
      const r=await fetch(url)
      check(r.ok,'未能加载游戏模块')
      test(new Uint8Array(await r.arrayBuffer()))
      select(undefined)
    },{refresh:false})
  }
  return <>
    <Box heading="游戏" kicker={game?.engine==='ridge'?'IGP2':game?'IGP1':'IGP'} className="games">
      <div className="editor">
        {game?.engine==='ridge'?<RidgePad key={revision} game={game}/>:game?<GamePad key={revision} game={game}/>:
          <div className="empty ridgeIntro"><Gamepad2/><span>选一个游戏，先在这里玩</span></div>}
        <div className="stack">
          <button className="btn btn-neutral" disabled={!!busy} onClick={()=>example(summitURL)}>试玩「叠峰 1024」</button>
          <button className="btn" disabled={!!busy} onClick={()=>example(gameURL)}>试玩「熄灯时刻」</button>
          {game?.engine==='ridge'&&<p>滑动棋盘或按方向键，Z 撤一步。<br/>在卡片上，短拨上下，长拨左右。</p>}
          {!native()&&<a className="link" href="./1024.html" target="_blank" rel="noreferrer">单独打开《叠峰 1024》 ↗</a>}
          <Choose accept=".igp" pick={f=>run('校验模块',async()=>{
            check(f.size===256,'请选择 256 字节的 IGP 文件');test(new Uint8Array(await f.arrayBuffer()))
            select(undefined)
          },{refresh:false})} disabled={!!busy}>导入 .IGP</Choose>
          <Slot t={4} ids={ids} value={i} onSelect={select}/>
          <InfoLink path="/blob/main/docs/games.md">模块开发指南</InfoLink>
          <InfoLink path="/blob/main/docs/game-prompt.md">给 AI 的开发提示词</InfoLink>
        </div>
      </div>
      {upgrade&&<p role="status">本地可以试玩。安装数字游戏需要卡片固件 4.1.4 或更新版本。</p>}
      <div className="actions">
        <button className="btn" disabled={!raw||!!busy} onClick={()=>run('导出游戏模块',async()=>save(fileName(4,i),raw!),{refresh:false})}>保存 IGP</button>
        <button className="btn btn-primary" disabled={!raw||upgrade||s.blocked||!s.writable} onClick={()=>s.putFiles(async()=>[{t:4,i,bytes:raw!}],ids.includes(i)?[fileName(4,i)]:[],()=>select(undefined))}>
          <Upload/>{previewing?'预览安装':'安装到卡片'}</button>
      </div>
    </Box>
    <Box heading="已安装模块" kicker={ids.length+' / 16'} action={s.refetch}>
      {s.state||(!ids.length?<div className="empty"><Gamepad2/>还没有安装游戏</div>:ids.map(k=><div className="stored" key={k}>
        <button className="entry" disabled={s.blocked} onClick={()=>run('读取游戏模块',async(signal,p)=>{
          test(await dev.transfer(4,k,null,p,signal));select(k)
        })}><Eye/>{fileName(4,k)}</button>{s.tools(4,k)}
      </div>))}
      <p>装好后，在卡片上打开「功能 → 游戏」。</p>
      {!previewing&&<div className="actions"><button className="btn btn-neutral" disabled={!!busy} onClick={()=>action(6)}>打开游戏库<ArrowRight/></button></div>}
    </Box>
  </>
}
export function Library({mode}:{mode:number}){
  const s=useStorage()
  const [legacy,select]=useState(false)
  const {previewing}=useCard()
  const original=mode===2&&!!s.files?.originals
  const View=mode===1?Gallery:mode===2?(original&&!legacy?Books:Reader):Games
  return <><HomeCheck files/>
    {original&&<div className="join mb-4" role="group" aria-label="书籍导入模式">
      <button aria-pressed={!legacy} className={'btn join-item'+(!legacy?' btn-neutral':'')} onClick={()=>select(false)}>原书与书架</button>
      <button aria-pressed={legacy} className={'btn join-item'+(legacy?' btn-neutral':'')} onClick={()=>select(true)}>TXT 自定义书封</button>
    </div>}
    <div className="split"><View key={previewing?"demo":"device"} store={s}/></div></>
}
