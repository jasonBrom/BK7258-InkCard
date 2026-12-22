import {useState} from 'react'
import {ArrowDownToLine,BookOpen,ChevronLeft,ChevronRight} from 'lucide-react'
import {Popup} from './ui'
import {useCard} from './session'
import {check} from './protocol'
import {save} from './desktop'
import {png} from './panel'
import cover from './folio.png'
import example from '../../examples/reader/lighthouse.epub?url'

const views=[
  ['书架','lighthouse_list'],['封面','lighthouse'],
  ['正文 1 / 3','lighthouse_first'],['正文 2 / 3','lighthouse_next'],['正文 3 / 3','lighthouse_end']
]

// Shipped with the console only. This never reserves a TF slot.
export function Story(){
  const {busy,run}=useCard()
  const [page,turn]=useState(-1)
  const download=()=>run('保存示例',async()=>{
    const r=await fetch(example)
    check(r.ok,'无法打开本地示例')
    await save('雾线以北.epub',new Uint8Array(await r.arrayBuffer()),'application/epub+zip')
  },{refresh:false})
  return <section aria-label="试读样书" className="border border-base-300">
    <div className="flex flex-wrap items-center justify-center gap-x-8 gap-y-6 bg-neutral bg-[url('./terrain.svg')] bg-cover bg-center p-5 text-neutral-content lg:py-9">
      <button className="w-[40%] max-w-48 min-w-32 -rotate-4 border-4 border-neutral-content bg-neutral shadow-xl transition-transform hover:rotate-0 motion-reduce:transition-none"
        onClick={()=>turn(1)} aria-label="看《雾线以北》封面">
        <img src={cover} width="264" height="400" alt="灯塔的光束扫过海面" className="h-auto w-full object-contain"/>
      </button>
      <div className="max-w-65 min-w-0 grow basis-48">
        <div className="flex items-center gap-2 font-mono text-xs font-semibold tracking-widest text-primary">
          <div className="h-2 w-2 bg-current"/> READER / 01</div>
        <h3 className="mt-3! mb-2! text-3xl! font-bold tracking-widest">雾线以北</h3>
        <div className="text-sm opacity-80">山岚手记　/　EPUB · 三章</div>
        <div className="mt-5 text-base/7">第一趟船把一只空木箱从镇上送来。箱子上写着灯塔的旧地址，邮戳印在一条泛蓝的纸带上。</div>
        <button className="btn btn-primary mt-6 min-h-11" onClick={()=>turn(2)}><BookOpen/>试读样书</button>
      </div>
    </div>
    <div className="flex flex-wrap items-center justify-between gap-3 bg-base-100 px-4 py-3">
      <span className="text-sm">本地示例 · 未写入卡片</span>
      <button className="btn btn-sm min-h-10" onClick={download} disabled={!!busy}><ArrowDownToLine/>保存 EPUB</button>
    </div>
    {page>=0&&<Popup title="雾线以北" close={()=>turn(-1)}>
      <div className="mt-4" onKeyDown={e=>{
        if(e.key==='ArrowLeft'||e.key==='ArrowRight'){
          e.preventDefault()
          turn(Math.max(0,Math.min(views.length-1,page+(e.key==='ArrowLeft'?-1:1))))
        }
      }}>
        <img className="mx-auto h-auto max-h-[60dvh] w-auto max-w-full border border-base-300 object-contain" alt={'卡片排版 · '+views[page][0]} src={png(views[page][1])} width="480" height="800"/>
        <div className="mt-3 flex items-center justify-between gap-1">
          <button className="btn btn-sm min-h-10" aria-label="前一屏" disabled={!page} onClick={()=>turn(page-1)}><ChevronLeft/>{page===1?'书架':page===2?'封面':'上页'}</button>
          <span className="font-mono text-sm">{views[page][0]}</span>
          <button className="btn btn-sm btn-neutral min-h-10" aria-label="后一屏" disabled={page===views.length-1} onClick={()=>turn(page+1)}>{!page?'封面':'下页'}<ChevronRight/></button>
        </div>
      </div>
    </Popup>}
  </section>
}
