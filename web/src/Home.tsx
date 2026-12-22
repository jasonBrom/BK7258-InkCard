import {useId,useState} from 'react'
import {Activity,ArrowDownToLine,Cloudy,Mountain,ScanLine,Droplets,Gauge,Thermometer,Wind,ChevronDown,Info,Radio,RefreshCw} from 'lucide-react'
import {Air,encoder,pageFor} from './protocol'
import {save} from './desktop'
import {Model} from './Model'
import {Box} from './ui'
import {useCard} from './session'
import {band,Metric,metrics,metricKeys,reading,fmt,csv,time} from './data'
const icons={iaq:Activity,temperature:Thermometer,humidity:Droplets,pressure:Gauge,gas:Radio,height:Mountain,tvoc:Wind,eco2:Cloudy}
const details:Record<Metric,string>={
  iaq:'取自 BME690 的动态室内空气指数。校准程度从 0 到 3，越高表示算法积累的基线信息越充分。请勿与室外 AQI 混用。',
  temperature:'卡片内的温度受充电和加热器影响。请在卡片稳定后，与同一位置的参考温度计对照。',
  humidity:'当前相对湿度。加热器切换后，等待传感器恢复再显示。',
  pressure:'卡片所在位置的绝对气压，会随天气与高度一起变化。',
  height:'根据气压和当前高度基准估算，可在卡片的海拔计中用已知高度校准。',
  tvoc:'基于气体传感器的等效估算，不能区分单一化合物或判断某种气体是否超标。',
  eco2:'根据气体传感器响应推算的等效 CO₂。需要实际二氧化碳浓度时请使用专用仪器。',
  gas:'同一加热方式下的气敏电阻会随环境变化。不同加热曲线下的阻值不能直接比较。',
}
function Trend({log,m}:{log:Air[],m:Metric}){
  const [hover,track]=useState<number>()
  const id=useId().replace(/:/g,'')
  const valid=log.map(x=>x[m]).filter(v=>v!=null)
  if(valid.length<2)return <div className="empty smallEmpty"><Activity/>再收到一组有效读数，就能画出曲线。</div>
  const lo=Math.min(...valid),hi=Math.max(...valid),avg=(lo+hi)/2
  const d=metrics[m][2]
  const f=10**d,range=Math.max(2/f,(hi-lo)*.65)
  const top=Math.ceil((avg+range)*f)/f,bottom=Math.floor((avg-range)*f)/f
  const start=log[0].at,stop=log.at(-1)!.at
  const x=(t:number)=>Math.max(0,Math.min(100,(t-start)/Math.max(1,stop-start)*100))
  const y=(v:number)=>(top-v)/(top-bottom)*100
  const pieces:string[]=[]
  let cursor='',last=0
  for(const a of log){
    const v=a[m]
    if(v==null||a.at-last>14000){if(cursor)pieces.push(cursor);cursor=''}
    if(v!=null)cursor+=(cursor?'L':'M')+(x(a.at)*8).toFixed(2)+' '+y(v).toFixed(2)
    last=a.at
  }
  if(cursor)pieces.push(cursor)
  let at=log.at(-1)!
  if(hover!=null)at=log.reduce((a,b)=>Math.abs(x(a.at)-hover)<Math.abs(x(b.at)-hover)?a:b)
  const v=at[m]
  return <>
    <div className="chart">
      {[top,(top+bottom)/2,bottom].map((n,i)=><div key={i} className="gridline" style={{top:(i*50)+'%'}}><span>{fmt(n,d)}</span></div>)}
      <div className="plot" onPointerMove={e=>{const r=e.currentTarget.getBoundingClientRect();track((e.clientX-r.x)/r.width*100)}} onPointerLeave={()=>track(undefined)}>
        <svg viewBox="0 0 800 100" preserveAspectRatio="none" role="img" aria-label={metrics[m][0]+' '+fmt(lo,d)+' 至 '+fmt(hi,d)}>
          <defs><linearGradient id={id} x1="0" x2="0" y1="0" y2="1"><stop stopColor="var(--signal)" stopOpacity=".72"/><stop offset="1" stopColor="var(--signal)" stopOpacity=".03"/></linearGradient></defs>
          {pieces.map((p,i)=>{
            const a=p.slice(1).split(' ')[0],b=p.split(/[LM]/).at(-1)!.split(' ')[0]
            return <g key={i}><path d={p+'L'+b+' 100L'+a+' 100Z'} fill={'url(#'+id+')'}/>
              <path d={p} fill="none" vectorEffect="non-scaling-stroke" stroke="var(--ink)" strokeWidth="2.25" strokeLinejoin="round" strokeLinecap="round"/></g>
          })}
        </svg>
        {v!=null&&<i className="point" style={{left:x(at.at)+'%',top:y(v)+'%'}}/>}
        {hover!=null&&<div className="timebar" style={{left:x(at.at)+'%'}}><b className={x(at.at)>55?'before':''}>{time(at.at)} · {reading(at,m)} {metrics[m][1]}</b></div>}
        <div className="axis">{[0,.25,.5,.75,1].map(k=><span key={k}>{time(start+(stop-start)*k)}</span>)}</div>
      </div>
    </div>
    <div className="statsLine"><span>最低 <b>{fmt(lo,d)}</b></span><span>平均 <b>{fmt(valid.reduce((x,y)=>x+y,0)/valid.length,d)}</b></span><span>最高 <b>{fmt(hi,d)}</b></span><span>{valid.length} 次</span></div>
  </>
}
function Readings({m,set}:{m:Metric,set:(n:Metric)=>void}){
  const {a,previewing,log,confirm}=useCard()
  const grade=band(a.iaq)
  const last=log.findLast(t=>t.iaq!==null)
  const headline=a.running?'正在采集':a.paused?'恢复中':'待采样'
  return <>
    <div className="airTop">
      <div>
        <button className="eyebrow" onClick={()=>confirm('室内空气指数',details.iaq+' 分级依次为优、良、中、较差、差、很差、极差。',()=>{},'知道了')}>室内空气指数 <span className="mono">IAQ</span> <Info/></button>
        <button className="valueHero" onClick={()=>set('iaq')} title="查看 IAQ 趋势">
          <strong>{reading(a,'iaq')}</strong><b data-level={Math.max(0,Math.ceil((grade.i-1)/2))}>{grade.i<0?headline:grade.label}</b>
        </button>
      </div>
      <div className="levelPart">
        <div className="flexline"><strong>{grade.i<0?(last?'上次 '+reading(last,'iaq')+' · '+time(last.at):'等待有效样本'):'区间  '+grade.range}</strong><span>校准 {a.accuracy} / 3</span></div>
        <div className="bands">{['优','良','中','较差','差','很差','极差'].map((v,i)=><span className={grade.i===i?'cur':''} key={v}>{v}</span>)}</div>
        <div className="sensorMeta"><i/>{previewing?'模拟数据':a.age<20000?'最近更新':'读数已过期'} <em/> {a.age<20000?time(a.at):'—'}</div>
      </div>
    </div>
    <div className="sensors">{(['temperature','humidity','pressure','height','tvoc','eco2'] as Metric[]).map(k=>{
      const Icon=icons[k]
      return <button className={m===k?'active':''} key={k} onClick={()=>set(k)} aria-pressed={k===m}>
        <div><Icon/>{metrics[k][0]}{k==='height'&&a.checkHeight&&<span className="bg-base-200 px-1.5 py-0.5 text-[11px] font-medium text-base-content">复核</span>}</div>
        <strong>{reading(a,k)}</strong><small>{metrics[k][1]}</small>
      </button>
    })}</div>
  </>
}
export function Home(){
  const {a,log,run,busy,action,previewing}=useCard()
  const [m,set]=useState<Metric>('iaq'),[length,period]=useState(300)
  const now=log.at(-1)?.at||0,trail=log.filter(h=>now-h.at<=length*1000)
  const exportLog=()=>run('导出读数',async()=>{
    const prefix=previewing?'inkcard-demo-':'inkcard-air-'
    await save(prefix+Date.now()+'.csv',encoder.encode(csv(log)),'text/csv')
    return '已导出本次连接收到的 '+log.length+' 条读数'
  },{refresh:false})
  return <div className="homeGrid">
    <div className="homeColumn">
      <section className="panel meterPanel" aria-label="环境读数">
        <div className="dashCap"><div><ScanLine/> 环境读数</div><span className="micro">BME690 <em/> {a.running?'采集中':'3 s'}</span></div>
        <Readings m={m} set={set}/>
      </section>
      <Box heading="变化趋势" className="trendBox" action={<div className="inlineSet">
        <select className="chooseTime" aria-label="曲线时间" value={length} onChange={e=>period(+e.target.value)}>
          <option value="300">近 5 分钟</option><option value="900">近 15 分钟</option><option value="3600">近 1 小时</option>
        </select>
        <button className="btn btn-sm" disabled={!!busy} onClick={exportLog}><ArrowDownToLine/>导出</button></div>}>
        <div className="metricPicker"><label><i/>{metrics[m][0]}<ChevronDown/><select value={m} aria-label="趋势指标" onChange={e=>set(e.target.value as Metric)}>{metricKeys.map(k=><option key={k} value={k}>{metrics[k][0]}</option>)}</select></label>
          <span className="unit">{reading(a,m)} {metrics[m][1]}</span></div>
        <Trend log={trail} m={m}/>
        {m==='height'&&a.checkHeight&&<a href="#settings" className="mt-3 flex items-center justify-between gap-2 bg-base-200 px-3 py-2 text-sm">
          海拔基准需要复核，当前数值仅供参考。<strong className="shrink-0 underline">查看校准</strong></a>}
        <details className="note"><summary>读数说明</summary><p>{details[m]} 趋势只保留本次连接的最近 1,200 条读数，断开后清除。</p></details>
      </Box>
    </div>
    <aside className="panel modelBlock">
      <header className="dashCap"><div><i className="cube"/> {pageFor(a.page,a.view)}</div><button className="btn btn-sm btn-ghost" disabled={!!busy||a.running} onClick={()=>previewing?run('刷新预览',async()=>{}):action(14)}><RefreshCw/>{previewing?'刷新':'清屏'}</button></header>
      <Model/>
    </aside>
  </div>
}
