import {test} from 'node:test'
import assert from 'node:assert/strict'
import {Controller,DeviceError,encoder,packet,put,u32,crc32,parseIndex,parseJacket,type BookEntry,canReplay} from '../src/protocol'

const inventory=packet(0,3,1)
inventory[79]=128;inventory[81]=inventory[82]=1
put(inventory,8,115);put(inventory,84,0xeecd5689)
const list=parseIndex(inventory)
const entry:BookEntry={index:127,slot:255,type:10,size:7250243,title:'日出',clipped:false}
const content=(w=13,h=101)=>{
  const t=encoder.encode('日出'),a=encoder.encode('小树')
  const b=new Uint8Array(28+t.length+a.length+Math.ceil(w/8)*h)
  b.set(encoder.encode('ICJ1'));put(b,4,list.epoch);put(b,8,list.revision);put(b,12,entry.index)
  put(b,16,entry.size);put(b,20,w+h*65536);b[24]=t.length;b[25]=a.length
  b.set(t,28);b.set(a,28+t.length);b.fill(0x55,28+t.length+a.length)
  return b
}
test('ICJ2 negotiates per shelf, decodes exact padded rows and rejects invalid runs',async()=>{
  const packed={...list,packedJackets:true}
  const make=(run:number[])=>{
    const b=content().slice(0,40+run.length)
    b[3]=50;b.set(run,40)
    return b
  }
  const bytes=make([1,85,85,129,0,185,0])
  assert.deepEqual(parseJacket(bytes,packed,entry),parseJacket(content(),list,entry))
  assert.deepEqual(parseJacket(content(),packed,entry),parseJacket(content(),list,entry))
  assert.throws(()=>parseJacket(bytes,list,entry))
  for(const run of [[],[0],[128,0],[255,1],[128,129,0,183,0],[129],[129,1,129,2],[5,1,2],
    [1,85,85,129,0,186,0],[1,85,85,129,0,185,0,0,0]]){
    assert.throws(()=>parseJacket(make(run),packed,entry))
  }
  const replies:number[]=[]
  const dev=new Controller({name:'fixture',async close(){},async exchange(q){
    replies.push(q[1])
    const a=packet(0,q[1],1)
    if(q[1]===10)return a
    if(q[1]===13)assert.equal(u32(q,12),1)
    if(q[1]===8)a.set(bytes,16)
    put(a,8,bytes.length);put(a,12,crc32(bytes))
    return a
  }})
  const v=inventory.slice();v[83]=1
  assert.deepEqual(await dev.jacket(parseIndex(v),entry,()=>{}),parseJacket(content(),list,entry))
  assert.deepEqual(replies,[13,8,10])
})
test('read a jacket in isolation, verify metadata, row padding and peer scope, then show on card',async()=>{
  const bytes=content(),checksum=crc32(bytes)
  const calls:number[]=[]
  let busy=false,damage=false
  const dev=new Controller({name:'fixture',async close(){},async exchange(q){
    calls.push(q[1])
    const a=packet(0,q[1],1)
    if(q[1]===10)return a
    assert.equal(q[3],127)
    if(q[1]!==8){
      assert.equal(u32(q,4),list.epoch);assert.equal(u32(q,8),list.revision)
      assert.equal(canReplay(q),false)
      if(q[1]===1){assert.equal(q[2],22);return a}
      if(busy){a[1]=3;return a}
    }
    assert.equal(q[2],20)
    if(q[1]===8){
      const at=u32(q,4);put(a,4,at)
      assert.equal(u32(q,12),checksum)
      a.set(bytes.subarray(at,at+176),16)
      if(damage)a[16]^=4
    }else {assert.equal(q[1],13);assert.equal(u32(q,12),0)}
    put(a,8,bytes.length);put(a,12,checksum)
    return a
  }})
  const [cover]=await Promise.all([dev.jacket(list,entry,()=>{}),dev.showJacket(list,127)])
  assert.deepEqual(calls.splice(0),[13,8,8,10,1])
  assert.deepEqual([cover.title,cover.author,cover.art?.w,cover.art?.h],['日出','小树',13,101])
  assert.deepEqual(cover.art?.pixels,bytes.subarray(40))
  const stop=new AbortController()
  await assert.rejects(dev.jacket(list,entry,n=>{if(n)stop.abort()},stop.signal))
  assert.deepEqual(calls.splice(0),[13,8,10])
  damage=true
  await assert.rejects(dev.jacket(list,entry,()=>{}),/校验/)
  assert.deepEqual(calls.splice(0),[13,8,8,10])
  busy=true
  await assert.rejects(dev.jacket(list,entry,()=>{}),DeviceError)
  assert.deepEqual(calls.splice(0),[13])
  await assert.rejects(dev.jacket({...list,jackets:false},entry,()=>{}))
  await assert.rejects(dev.showJacket(list,128))
  assert.equal(calls.length,0)
})

test('jacket view rejects stale epoch, swapped book, impossible dimensions, damaged title and trailing bytes',()=>{
  for(const offset of [0,4,8,12,16,20,22,24,25,26,27,28]){
    const bytes=content();bytes[offset]^=255
    assert.throws(()=>parseJacket(bytes,list,entry))
  }
  for(const bytes of [content(1,0),content(0,1),content(385,10),content(1,401),
    content().slice(0,-1),content(0,0).slice(0,10)]){
    assert.throws(()=>parseJacket(bytes,list,entry))
  }
  assert.equal(parseJacket(content(0,0),list,entry).art,undefined)
  assert.equal(parseJacket(content(384,400),list,entry).art?.pixels.length,19200)
})
