import test from 'node:test'
import assert from 'node:assert/strict'
import {remaining,trackTransfer} from '../src/progress'
import {luminance} from '../src/print'

test('Show acknowledged units below one percent and coalesce very fast updates',()=>{
  const update=trackTransfer()
  assert.equal(update(0,192016,0)?.estimate,'')
  assert.equal(update(176,192016,80)?.position,'176 / 192,016 B')
  assert.equal(update(352,192016,90),undefined)
  assert.equal(update(176,192016,400),undefined)
  assert.equal(update(352,192016,500),undefined)
  assert.equal(update(880,192016,3999)?.estimate,'')
  assert.equal(update(1760,192016,8000)?.estimate,'传输约剩 15 分钟')
  assert.equal(update(192016,192016,8100)?.estimate,'传输结束，等待确认')
  assert.equal(update(192017,192016,8103),undefined)
  assert.equal(update(15,999,10000)?.estimate,'')
  assert.equal(update(0,0,10),undefined)
})

test('A count of gas cycles is not a count of bytes',()=>{
  const update=trackTransfer(true)
  assert.deepEqual(update(0,60,1),{percent:0,position:'0 / 60 轮',estimate:''})
  assert.deepEqual(update(6,60,5001),{percent:10,position:'6 / 60 轮',estimate:'传输约剩 45 秒'})
  assert.equal(remaining(5400),'1 小时 30 分')
  assert.equal(remaining(.25),'1 秒')
})

test('All grayscale levels at all 31 contrast stops follow exact integer percent rounding',()=>{
  const rgba=Uint8ClampedArray.from({length:1024},(_,j)=>j%4===3?255:Math.floor(j/4))
  for(let q=50;q<=200;q+=5){
    const target=Uint8ClampedArray.from({length:256},(_,k)=>128+Math.floor(((k-128)*q+50)/100))
    assert.deepEqual(luminance(rgba,q/100),new Uint8Array(target))
  }
})
