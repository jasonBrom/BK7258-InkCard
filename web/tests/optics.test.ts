import {test} from 'node:test'
import assert from 'node:assert/strict'
import frames from '../optics/masks.json'
// @ts-expect-error The same standalone analysis module is inlined into meter.html.
import {Meter} from '../optics/measure.mjs'

const templates=Meter.masks(frames)
test('Recover known shifts of either sign from both badge layouts',()=>{
  for(let version=0;version<2;version++)for(const shift of [-10,0,18]){
    const img=Meter.bench(templates,version,3,2,shift,{scale:2.25,tilt:-.02,skew:.025})
    const result=Meter.measure(img,templates,version,img.L,img.R,3,2)
    assert.equal(result.count,version?406:392)
    assert.ok(Math.abs(result.delta-shift)<1.5)
    assert.ok(Math.abs(result.ctrl)<3)
    assert.equal(result.radius,2)
  }
})
test('Do not report a number for mismatched photos or ambiguous labels',()=>{
  const img=Meter.bench(templates,1,3,2)
  const read=(prev:number,now:number)=>Meter.measure(img,templates,1,img.L,img.R,prev,now)
  assert.throws(()=>read(3,1),/等级|字形/)
  assert.throws(()=>read(2,2),/相同/)
  assert.throws(()=>Meter.measure(img,templates,1,img.R,img.L,3,2))
  const pair=Meter.bench(templates,1,5,6)
  assert.throws(()=>Meter.measure(pair,templates,1,pair.L,pair.R,5,6),/过少/)
  img.gray.fill(128)
  assert.throws(()=>read(3,2),/边线/)
})
