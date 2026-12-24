import {test} from 'node:test'
import assert from 'node:assert/strict'
import {simulated} from '../src/demo'
import {parseSnapshot} from '../src/protocol'
import {trendSeries} from '../src/trend'

const point=(at:number,value:number|null)=>({...parseSnapshot(simulated(2)),at,humidity:value})

test('air trend ignores warmup and unfinished tail, centres single samples',()=>{
  const log=[point(100,null),point(250000,41.6),point(300000,null)]
  assert.equal(trendSeries([], 'humidity'),undefined)
  assert.equal(trendSeries(log.slice(0,1),'humidity'),undefined)
  const only=trendSeries(log,'humidity')!
  assert.equal(only.axis.length,1)
  assert.equal(only.dots.length,1)
  assert.equal(only.pieces.length,0)
  assert.equal(only.points[0].x,50)
  assert.equal(only.average,41.6)
  log.splice(2,0,point(253000,41.6))
  const both=trendSeries(log,'humidity')!
  assert.deepEqual(both.points.map(p=>p.x),[0,100])
  assert.equal(both.points[0].y,both.points[1].y)
  assert.equal(new Set(both.axis.map(p=>p.label)).size,2)
})

test('isolated observations remain visible, holes and long outages never get a line',()=>{
  const log=[point(0,45),point(3000,null),point(6000,43),point(9000,44),point(30000,50)]
  const t=trendSeries(log,'humidity')!
  assert.deepEqual(t.points.map(p=>p.x),[0,20,30,100])
  assert.equal(t.pieces.length,1)
  assert.equal(t.dots.length,4)
  assert.deepEqual([t.lo,t.hi,t.average],[43,50,45.5])
  const burst=trendSeries([point(100,1),point(200,2)],'humidity')!
  assert.equal(new Set(burst.axis.map(p=>p.label)).size,2)
  const same=trendSeries([point(100,1),point(100,2)],'humidity')!
  assert.deepEqual(same.points.map(p=>p.x),[50,50])
  assert.equal(same.pieces.length,0)
  const full=trendSeries(Array.from({length:1200},(_,i)=>point(i*3000,i===1198?null:35)),'humidity')!
  assert.equal(full.pieces.length,1)
  assert.equal(full.dots.length,1)
  assert.equal(full.dots[0].x,100)
  assert.equal(full.axis.length,5)
})
