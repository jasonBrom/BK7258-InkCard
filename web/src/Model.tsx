import {useEffect,useRef,useState} from 'react'
import {Scan,Rotate3D,RotateCcw,ChevronDown,Check} from 'lucide-react'
import {useCard} from './session'
import {labels,pageFor} from './protocol'
import {png,screen,project} from './panel'
import type {chassis} from './chassis'

export function Model(){
  const {a,picture,action,busy,previewing}=useCard()
  const mount=useRef<HTMLDivElement>(null)
  const obj=useRef<Awaited<ReturnType<typeof chassis>>|null>(null)
  const [ready,live]=useState(false)
  const [tilt,turn]=useState([-.09,-.46,-.075])
  const [drag,move]=useState<number[]>()
  const [front,face]=useState(false)
  const [err,failed]=useState(false)
  const [fallback,flat]=useState('')
  const [warm,setWarm]=useState(false)
  useEffect(()=>{
    const load=new AbortController()
    import('./chassis').then(async({chassis})=>{
      if(load.signal.aborted||!mount.current)return
      const next=await chassis(mount.current,load.signal)
      if(load.signal.aborted){next.dispose();return}
      obj.current=next
      live(true)
    }).catch(()=>{if(!load.signal.aborted)failed(true)})
    return ()=>{load.abort();obj.current?.dispose();obj.current=null}
  },[])
  useEffect(()=>obj.current?.ivory(warm),[warm,ready])
  useEffect(()=>{
    let mounted=true
    project(a,a.page===1&&a.view===2?picture?.url:undefined,previewing).then(img=>{
      if(!mounted)return
      if(obj.current)obj.current.update(img)
      else flat(img.toDataURL())
    }).catch(()=>{if(mounted)flat(png(screen(a,previewing)))})
    return ()=>{mounted=false}
  },[a,ready,picture,previewing])
  useEffect(()=>obj.current?.rotate(...tilt),[tilt,ready])
  function reposition(){
    turn(front?[0,0,0]:[-.09,-.46,-.075])
  }
  return <div className="modelPart">
    <div className="modelFrame">
      <div className="modelLabel"><i className="lit"/>{err?'正面预览':'3D 预览'}</div>
      <div className="modelBtns">
        {ready&&<button className="btn btn-square btn-ghost btn-sm" title={warm?'石墨黑':'本色尼龙'}
          aria-label="切换尼龙颜色" aria-pressed={warm} onClick={()=>setWarm(!warm)}>
          <i aria-hidden="true" className="nylonDot" style={{background:warm?'#37383c':'#ede9df'}}/>
        </button>}
        <button className={'btn btn-square btn-ghost btn-sm '+(front?'pressed':'')} title={front?'立体视图':'正视图'} aria-label="切换正视图" onClick={()=>{turn(front?[-.09,-.46,-.075]:[0,0,0]);face(!front)}}><Scan/></button>
        <button className="btn btn-square btn-ghost btn-sm" title="重置视角" aria-label="重置视角" onClick={reposition}><RotateCcw/></button>
      </div>
      <div className="shade"/><div className="ticks"/><div className="ticks right"/>
      <div className="engrave">ID62R　 /　PA12</div>
      <div ref={mount} tabIndex={0} className={'viewport '+(drag?'dragged':'')} aria-label="卡片外观，可拖动或用方向键旋转"
        onDoubleClick={reposition}
        onKeyDown={e=>{
          if(e.key.startsWith('Arrow')){e.preventDefault();turn(([x,y,z])=>[
            x+(e.key==='ArrowUp'?-.09:e.key==='ArrowDown'?.09:0),y+(e.key==='ArrowLeft'?-.13:e.key==='ArrowRight'?.13:0),z])}
        }}
        onPointerDown={e=>{e.currentTarget.setPointerCapture(e.pointerId);move([e.clientX,e.clientY,...tilt])}}
        onPointerUp={()=>move(undefined)} onPointerCancel={()=>move(undefined)} onLostPointerCapture={()=>move(undefined)}
        onPointerMove={e=>{if(drag)turn([Math.max(-1.25,Math.min(1.25,drag[2]+(e.clientY-drag[1])*.008)),drag[3]+(e.clientX-drag[0])*.013,drag[4]])}}>
        {!ready&&<div className="modelFallback" style={{transform:'perspective(700px) rotateX('+(-tilt[0])+'rad) rotateY('+Math.min(1.2,Math.max(-1.2,tilt[1]))+'rad) rotateZ('+(-tilt[2])+'rad)'}}>
          <img alt="屏幕示意" className="h-auto object-contain" width="480" height="800" src={fallback||png(screen(a,previewing))}/></div>}
      </div>
      <div className="dragNote"><Rotate3D/> 拖动旋转 <em/> 双击复位</div>
    </div>
    <div className="pagePanel">
      <div className="flexline"><h3>{previewing?'切换预览':'切换设备页面'}</h3><span className="quiet">{a.page===3&&previewing?'示例书籍':'页面示意'}</span></div>
      <div className="miniGrid">{[0,1,3,7].map(i=><button key={i} disabled={!!busy||a.running} className={i===a.page&&(a.view===0||i===1&&a.view===2||i===3&&a.view===3)?'selected':''} onClick={()=>action(i)}>
        <img width="480" height="800" className="h-auto object-contain" src={png(['air_ready','02photo','',a.bookCount||previewing?'lighthouse':'book_absent','','','','hub_functions'][i])} alt=""/>
        <span>{['空气','相框','','阅读','','','','菜单'][i]}</span>{i===a.page&&a.view<1&&<Check/>}
      </button>)}</div>
      <label className="selectLine"><span>更多页面</span><span className="activeName">{pageFor(a.page,a.view)} <ChevronDown/></span>
        <select aria-label="更多页面" value="" disabled={!!busy||a.running} onChange={e=>{if(e.target.value)action(Number(e.target.value))}}>
          <option value="">选择页面</option>
          {labels.map((l,i)=>![0,1,3,7].includes(i)&&<option key={i} value={i}>{l}</option>)}
          <option value="10">空气趋势</option><option value="16">海拔计</option>
        </select>
      </label>
    </div>
  </div>
}
