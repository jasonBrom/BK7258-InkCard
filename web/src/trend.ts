import type {Air} from './protocol'
import {metrics,time,type Metric} from './data'

type Point={at:number,value:number,x:number,y:number}
type Segment={path:string,left:number,right:number}

// Select the requested time window before calling this. A sensor waking up
// late should get all of the width without inventing earlier measurements.
export function trendSeries(log:Air[],metric:Metric){
  const digits=metrics[metric][2],factor=10**digits
  const points:Point[]=[],runs:Point[][]=[]
  let sum=0,lo=Infinity,hi=-Infinity,start=Infinity,stop=-Infinity
  let run:Point[]|undefined
  for(const a of log){
    const value=a[metric]
    if(value==null||!Number.isFinite(value)||!Number.isFinite(a.at)){run=undefined;continue}
    const last=run?.at(-1)
    if(!last||a.at<=last.at||a.at-last.at>14000){run=[];runs.push(run)}
    const p={at:a.at,value,x:0,y:0}
    points.push(p)
    run!.push(p)
    start=Math.min(start,a.at);stop=Math.max(stop,a.at)
    lo=Math.min(lo,value);hi=Math.max(hi,value);sum+=value
  }
  if(!points.length)return
  const middle=(hi+lo)/2,range=Math.max(2/factor,(hi-lo)*.65)
  const top=Math.ceil((middle+range)*factor)/factor,bottom=Math.floor((middle-range)*factor)/factor
  const span=stop-start
  for(const p of points){
    p.x=span?(p.at-start)/span*100:50
    p.y=(top-p.value)/(top-bottom)*100
  }
  const pieces:Segment[]=[],dots:Point[]=[]
  for(const r of runs){
    if(r.length>1)pieces.push({
      path:r.map(({x,y},i)=>(i?'L':'M')+(x*8).toFixed(2)+' '+y.toFixed(2)).join(''),
      left:r[0].x*8,right:r.at(-1)!.x*8,
    })
    // A path with just a move command is invisible, even with round caps.
    if(r.length===1||points.length<=12)dots.push(...r)
  }
  const ticks=!span?1:points.length<3||span<2000?2:points.length<5||span<4000?3:5
  const axis=Array.from({length:ticks},(_,i)=>{
    const x=ticks===1?50:i*100/(ticks-1)
    const stamp=Math.round(start+span*x/100)
    return {x,label:time(stamp)+(span>0&&span<1000?'.'+String(stamp%1000).padStart(3,'0'):'')}
  })
  return {digits,lo,hi,average:sum/points.length,top,bottom,points,pieces,dots,axis}
}
