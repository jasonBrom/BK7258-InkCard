import { useEffect, useRef, useState } from 'react'
import { ArrowLeft, ArrowUp, ArrowDown, ArrowRight, RotateCcw, Undo2 } from 'lucide-react'
import type { Ridge } from './game'
import { peakNew, peakNext, peakSlide, type RidgeState } from './ridge.js'

type Turn = { now:RidgeState, before?:RidgeState }
function start(room:Ridge['rooms'][number]):Turn{
  const seed=room.par?413:Math.floor(Math.random()*0x100000000)
  return {now:{...peakNew(false,seed),board:room.tiles.slice()}}
}

// All imported rooms come from readGame. Never evaluate module bytes as scripts.
export function RidgePad({game}:{game:Ridge}){
  const surface=useRef<HTMLDivElement>(null)
  useEffect(()=>{surface.current?.focus({preventScroll:true})},[])
  const [index,pick]=useState(0)
  const [turns,update]=useState(()=>game.rooms.map(start))
  const drag=useRef<{id:number,x:number,y:number}|null>(null)
  const {now,before}=turns[index]
  const replace=(next:Turn)=>update(old=>old.map((v,i)=>i===index?next:v))
  function play(dir:number){
    const next=peakSlide(now,dir)
    if(next)replace({now:next,before:now})
  }
  const undo=()=>{if(before)replace({now:before})}
  const arrows=[ArrowUp,ArrowRight,ArrowDown,ArrowLeft]
  const title=now.end==='win'?'登顶 1024':now.end==='loss'?'没有可走的方向':'下一个  '+(1<<peakNext(now.seed))
  return <div ref={surface} className="playArea ridgePad" tabIndex={0} aria-label={game.title} onKeyDown={e=>{
    if(e.altKey||e.ctrlKey||e.metaKey)return
    const dir=['arrowup','arrowright','arrowdown','arrowleft','w','d','s','a'].indexOf(e.key.toLowerCase())
    if(dir>=0){e.preventDefault();if(!e.repeat)play(dir%4)}
    if(e.key.toLowerCase()==='z'&&!e.repeat)undo()
  }}>
    <h3>{game.title}</h3>
    <div className="ridgeRoutes">
      {game.rooms.map(({par},k)=><button key={k} aria-pressed={index===k} className="btn btn-sm" onClick={()=>pick(k)}>
        {game.rooms.length>2?(k+1)+' · ':''}{par?par+' 步挑战':'自由登山'}
      </button>)}
    </div>
    <div className="ridgeInfo" role="status"><b>{now.score} 分</b><span>{now.moves} 步</span><span>{title}</span></div>
    <div className="ridgeGrid" role="group" aria-label="数字棋盘"
      onPointerDown={e=>{
        if(!e.isPrimary||e.button!==0)return
        e.currentTarget.setPointerCapture(e.pointerId)
        e.currentTarget.parentElement?.focus({preventScroll:true})
        drag.current={id:e.pointerId,x:e.clientX,y:e.clientY}
      }} onLostPointerCapture={()=>{drag.current=null}}
      onPointerUp={e=>{
        const d=drag.current
        if(!d||d.id!==e.pointerId)return
        drag.current=null
        const x=e.clientX-d.x,y=e.clientY-d.y
        if(Math.max(Math.abs(x),Math.abs(y))>=14)play(Math.abs(x)>Math.abs(y)?x>0?1:3:y>0?2:0)
      }}>
      {now.board.map((v,i)=><span key={i} className={'rank-'+v+(i===now.spawn?' spawn':'')}
        aria-label={(1+Math.floor(i/4))+' 行 '+(1+i%4)+' 列 '+(v?1<<v:'空')}>
        {!!v&&<>{1<<v}<i style={{width:(8*v)+'%'}}/></>}
      </span>)}
    </div>
    <div className="ridgeWay">
      {[3,0,2,1].map(i=>{
        const Arrow=arrows[i]
        return <button key={i} aria-label={['向上','向右','向下','向左'][i]} className="btn btn-neutral" disabled={!!now.end} onClick={()=>play(i)}><Arrow/></button>
      })}
    </div>
    <div className="ridgeWay">
      <button className="btn" disabled={!before} onClick={undo}><Undo2/>撤一步</button>
      <button className="btn" onClick={()=>replace(start(game.rooms[index]))}><RotateCcw/>重新开始</button>
    </div>
  </div>
}