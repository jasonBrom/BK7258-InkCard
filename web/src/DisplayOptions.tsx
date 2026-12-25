import {useEffect,useRef,useState} from 'react'
import {ArrowRight,Monitor} from 'lucide-react'
import {panelFields,panelRequest} from './protocol'
import {useCard,errorText} from './session'
import {Box} from './ui'
import {png} from './panel'

export function Feedback(){
  const {a}=useCard()
  const [result,set]=useState('')
  const prev=useRef(a.confirm)
  useEffect(()=>{
    if(prev.current===1&&a.confirm>1)set(['','','设备已确认，请核对读数或选项','操作已取消或确认超时','保存失败，请在卡片上检查供电和存储'][a.confirm])
    if(!a.confirm||a.confirm===1)set('')
    prev.current=a.confirm
  },[a.confirm])
  return result?<div className="soft">{result}</div>:null
}

// A physical confirmation may arrive on another page. Keep the controller
// that supplied the value alongside it and re-read after a decision.
function useDisplayOptions(){
  const {a,dev,run,issue,busy,previewing,notice}=useCard()
  const [saved,setSaved]=useState<{card:typeof dev,values:number[]}>()
  const [error,setError]=useState('')
  const [tick,refresh]=useState(0)
  const values=saved?.card===dev?saved.values:undefined
  const locked=!values||!!issue||!!busy||(!previewing&&(a.confirm===1||a.running||!!a.page||!!a.view))
  useEffect(()=>{
    if(a.confirm===1||issue)return
    let live=true
    setError('')
    dev.panel().then(values=>{if(live)setSaved({card:dev,values})},err=>{
      if(live){setSaved(undefined);setError(errorText(err))}
    })
    return ()=>{live=false}
  },[dev,a.confirm,a.page,a.view,issue,tick])
  function choose(i:number,n:number){
    if(locked||!values||n===values[i])return
    void run(previewing?'预览设置':'等待卡片确认',async()=>{
      await dev.send(panelRequest(i,n,values[i]))
      if(!previewing)notice('请在卡片上核对并短按中键')
    }).then(ok=>{if(!ok||previewing)refresh(t=>t+1)})
  }
  const field=(i:number)=>{
    const [name,choices]=panelFields[i]
    return <label key={i} className="switchLine">{name}
      <select aria-label={name} className="select" disabled={locked} value={values?.[i]??''}
        onChange={e=>choose(i,Number(e.target.value))}>
        {!values&&<option value="">—</option>}
        {choices.map((t,j)=><option key={t} value={j}>{t}</option>)}
      </select></label>
  }
  const retry=error&&<div className="warn">{error} <button className="btn btn-sm" onClick={()=>refresh(t=>t+1)}>重新读取</button></div>
  return {values,choose,field,locked,retry}
}

export function PanelOptions(){
  const {field,retry}=useDisplayOptions()
  return <>
    <Box heading="显示设置" kicker="DISPLAY">
      {retry}
      <div className="options deviceFields">{[0,1,2].map(field)}</div>
      <small className="quiet">默认图片用于书封和跟随系统的相框。深度清屏在卡片上启动。</small>
    </Box>
    <Box heading="按键设置" kicker="CONTROLS">
      <div className="options deviceFields">{[3,4].map(field)}</div>
    </Box>
  </>
}

export function FrameOptions(){
  const {a,action,previewing,busy}=useCard()
  const {values,choose,field,locked,retry}=useDisplayOptions()
  const pick=values?.[6],style=values?.[5]
  const source=values&&pick===0?'跟随系统 · '+panelFields[2][1][values[2]]:
    pick===1?'按文件 · 使用照片保存的处理方式':pick===6||pick===7?'四灰全刷，保留原片明暗':''
  return <>
    {retry}
    <Feedback/>
    <div role="group" aria-label="相框样式" className="mb-4 grid grid-cols-4 gap-2">
      {panelFields[5][1].map((label,i)=><button key={i} disabled={locked} aria-pressed={style===i}
        className={'grid cursor-pointer justify-items-center gap-2 border p-1 pt-2 text-sm font-semibold transition-colors disabled:cursor-default '+
          (style===i?'border-neutral bg-primary text-primary-content':'border-base-300 bg-base-200 hover:border-neutral')}
        onClick={()=>choose(5,i)}>
        <img width="480" height="800" className="h-auto w-4/5 max-w-20 object-contain border border-base-content/20" src={png(['08album','frame_matte','frame_print','frame_reverse'][i])} alt=""/>
        {label}
      </button>)}
    </div>
    <div className="options deviceFields">{field(6)}</div>
    {source&&<small className="quiet">{source}</small>}
    <div className="mt-4 flex flex-wrap items-center justify-between gap-3">
      <span className="text-sm">{values&&'当前　'+panelFields[5][1][values[5]]+' / '+panelFields[6][1][values[6]]}</span>
      {!previewing&&(a.page!==0||a.view!==0)?
        <button className="btn btn-sm min-h-10" disabled={!!busy||a.confirm===1||a.running||a.view===37&&a.ownerScreen!==1} onClick={()=>action(0)}>回主页修改<ArrowRight/></button>:
        <button className="btn btn-sm btn-neutral min-h-10" disabled={!!busy||a.running} onClick={()=>action(1)}><Monitor/>打开相框</button>}
    </div>
  </>
}
