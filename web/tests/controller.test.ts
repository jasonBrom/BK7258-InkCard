import {test} from 'node:test'
import assert from 'node:assert/strict'
import {readFileSync} from 'node:fs'
import {apply,readGame} from '../src/game'
import {Demo,simulated} from '../src/demo'
import {appendHistory,band,csv} from '../src/data'
import {Controller,ShortUsbFrame,canReplay,panelFields,parsePanel,panelRequest,packet,put,u32,parseSnapshot,parseIdle,crc32,Link,encoder,Type,jobPacket,jobName} from '../src/protocol'
import {validate,halftone,makeJacket,makePhoto} from '../src/media'
import {fetchBatch} from '../src/capture'
import {inspectOTA} from '../src/ota'

const lights=()=>new Uint8Array(readFileSync(new URL('../../examples/lights/G00.IGP',import.meta.url)))
const ignore=()=>{}
test('D17 preserves multi-week idle counters and rejects unknown rates',()=>{
  const b=new Uint8Array(192);b[4]=1
  put(b,28,23456);put(b,32,1);put(b,8,23)
  assert.equal(parseIdle(b).seconds,(2**32+23456)/1000)
  assert.equal(parseIdle(b).votes,23)
  assert.equal(parseIdle(b).hasPeriodStats,false)
  b[46]=1;assert.equal(parseIdle(b).period,undefined)
  b[47]=2
  ;[60000,30000,320000,45000,45000,20000,130000,90000,8800,601000].forEach((n,i)=>put(b,48+8*i,n))
  put(b,128,11)
  const p=parseIdle(b).period!
  assert.equal(p.total,650000);assert.equal(p.ongoing,false);assert.equal(p.activations,11)
  assert.deepEqual(p.levels,[60000,30000,320000,45000,45000,20000,130000])
  assert.equal(p.requested,90000);assert.equal(p.drive,8800);assert.equal(p.permitted,601000)
  b[47]=1;put(b,100,1);assert.equal(parseIdle(b).period!.total,2**32+650000)
  for(const k of [47,111,119,127]){const bad=b.slice();bad[k]^=128;assert.throws(()=>parseIdle(bad))}
  b[44]=5;assert.throws(()=>parseIdle(b))
})

test('D17 WAK1 covers all battery intervals even without a period',()=>{
  const b=new Uint8Array(192);b[4]=1
  const counts=[100,15,3,4,650,5,7500,231,2,7012,8]
  counts.forEach((n,i)=>put(b,136+4*i,n))
  assert.equal(parseIdle(b).wake,undefined)
  b.set([87,65,75,49],132)
  const s=parseIdle(b)
  assert.equal(s.period,undefined)
  assert.deepEqual(s.wake,{keyIrqs:100,actions:15,levelEdges:3,usbIrqs:4,
    samples:650,warnings:5,maxLate:7500,batterySamples:231,
    batteryWarnings:2,batteryMaxLate:7012,batteryActions:8})
  put(b,136,0xffffffff);assert.equal(parseIdle(b).wake!.keyIrqs,4294967295)
  b[135]=50;assert.equal(parseIdle(b).wake,undefined)
})

test('Home Assistant and battery capabilities use flags, never the firmware label',()=>{
  const a=simulated(0)
  a[68]=1
  const old=parseSnapshot(put(a,16,63))
  assert.ok(old.beacon&&!old.inkBeacon&&!old.extended)
  const ink=parseSnapshot(put(a,16,63|(1<<17)|(1<<18)|(2<<19)|(1<<21)|(1<<22)))
  assert.ok(ink.inkBeacon&&ink.extended&&ink.quiet&&ink.paperIdle)
  assert.equal(ink.powerMode,2)
  a[68]=0
  assert.equal(parseSnapshot(a).extended,false)
})

test('IAQ bands match displayed integer on card. Stale and missing values stay blank',()=>{
  assert.deepEqual([0,50,50.49,50.51,100,101,151,201,251,351,500,null].map(x=>band(x).i),[0,0,0,1,1,2,3,4,5,6,6,-1])
  const raw=simulated(3)
  const snap=parseSnapshot(put(raw,28,-421))
  assert.equal(snap.temperature,-4.21)
  assert.equal(parseSnapshot(put(raw,12,20000)).temperature,null)
  const nosensor=parseSnapshot(put(put(raw,12,14),16,256))
  assert.equal(nosensor.online,true)
  assert.equal(nosensor.iaq,null)
  assert.equal(appendHistory([snap],snap).length,1)
  assert.equal(appendHistory([snap],{...snap,seq:0}).length,1)
  assert.ok(!csv([nosensor]).includes('null'))
})
test('IGP1 host and card implement the same finite operations. All six levels have solutions',()=>{
  const b=lights(),g=readGame(b)
  assert.ok(g.engine==='lights')
  assert.equal(g.levels.length,6)
  for(const {initial,goal} of g.levels){
    let found=false
    for(let mask=1;mask<2**(g.w*g.h)&&!found;mask++){
      let c=initial
      for(let i=0;i<g.w*g.h;i++)if(mask&(1<<i))c=apply(g,c,i)
      found=c===goal
    }
    assert.ok(found)
  }
  b[144]=7;put(b,4,crc32(b.subarray(8)))
  assert.throws(()=>readGame(b))
})
test('validate TF contents and book pairing before transfer',()=>{
  const photo=makePhoto(new Uint8Array(48000))
  validate(1,photo)
  photo[77]++;assert.throws(()=>validate(1,photo))
  assert.equal(halftone(new Uint8ClampedArray(12).fill(255),3,1,1,'solid')[0]&0xe0,0xe0)
  const txt=encoder.encode('书名\n同一份正文\n'.repeat(128)),art={pixels:new Uint8Array(3*11),w:23,h:11}
  const b=makeJacket(txt,'观山','山岚',art)
  assert.equal(validate(3,b),b)
  assert.equal(u32(b,12),crc32(txt.slice(0,512)))
  assert.equal(u32(b,16),crc32(txt))
  assert.throws(()=>validate(2,Uint8Array.of(0xff)))
  assert.throws(()=>validate(2,Uint8Array.of(0)))
  for(const text of ['inkcard://connect','https://ink.example/','你好'])validate(5,encoder.encode(text))
  for(const s of ['https://a..b','https://example.com:90','http://a','abc\nxyz','多'.repeat(13),'abc\u202exyz'])assert.throws(()=>validate(5,encoder.encode(s)))
})
test('queued file protocol, rollback on cancellation and conflict protection',async()=>{
  const d=new Controller(new Demo())
  const b=makePhoto(Uint8Array.from({length:48000},(_,i)=>i&255))
  const stop=new AbortController()
  await assert.rejects(d.transfer(1,3,b,n=>{if(n>700)stop.abort()},stop.signal))
  assert.deepEqual((await d.list()).photos,[])
  await Promise.all([d.transfer(1,3,b,ignore),d.air(),d.transfer(4,15,lights(),ignore)])
  assert.deepEqual((await d.list()).photos,[3])
  assert.deepEqual((await d.list()).games,[15])
  assert.deepEqual(await d.transfer(1,3,null,ignore),b)
  await assert.rejects(d.transfer(1,3,b,ignore))
  await d.action(11,3)
  assert.equal((await d.air()).view,2)
  assert.equal((await d.air()).photo,2)
  await d.action(13)
  assert.equal((await d.air()).photo,0)
  await d.action(12)
  assert.equal((await d.air()).photo,2)
  await d.action(0)
  await d.transfer(1,3,'remove',ignore)
  assert.equal((await d.list()).photos.length,0)
  for(const t of [6,7,8] as Type[])await assert.rejects(d.transfer(t,0,'remove',ignore))
  await assert.rejects(d.transfer(4,16,lights(),ignore))
})
test('D3 identifies an SD timeout without guessing from an old I/O error or another command',async()=>{
  let reason=1
  class SilentCard extends Demo{
    async exchange(q:Uint8Array){
      const reply=new Uint8Array(192)
      reply.set([68,6,q[1],1])
      reply.set([84,70,reason],88)
      return reply
    }
  }
  const c=new Controller(new SilentCard())
  await assert.rejects(c.list(),/卡片没有响应/)
  await assert.rejects(c.send(packet(7)),/读写失败/)
  reason=0
  await assert.rejects(c.list(),/读写失败/)
})
test('reordered response aborts without committing an incomplete upload',async()=>{
  class Disordered extends Demo{
    ops:number[]=[]
    async exchange(q:Uint8Array){this.ops.push(q[1]);const b=await super.exchange(q);if(q[1]===5)b[4]^=1;return b}
  }
  const wire=new Disordered()
  await assert.rejects(new Controller(wire).transfer(4,0,lights(),ignore),/偏移/)
  assert.deepEqual(wire.ops,[4,5,10])
})
function batchWire(hp:number,corrupt=false,skip=false):Link{
  const id=127
  const header=jobPacket(3,id)
  header[1]=0;header[2]=3;header[184]=17
  const a=header.subarray(40,60)
  a.set(encoder.encode('J017'));put(a,4,id);put(a,8,1);a.set([hp,2,1,1],12);put(a,16,crc32(a.slice(0,16)))
  const ticks=hp===1?[5,2,10,30,5,5,5,5,5,5]:[24,2,22,2,22,24,24,24,24,24]
  let tick=230
  const cycles=[1,2].map(seq=>{
    const b=new Uint8Array(200)
    for(let i=0;i<10;i++){
      tick+=ticks[i]
      if(i===0&&seq===2&&skip)tick++
      const step=b.subarray(i*20)
      step[0]=seq;put(step,2,tick*140);put(step,6,2100);put(step,8,4500)
      put(step,10,100180);put(step,13,109000+i);step.set([i,tick&255,1],17)
    }
    return b
  })
  return {name:'BME test',async close(){},async exchange(q){
    const r=header.slice()
    const [seg,row,half]=q.subarray(12,15)
    if(!seg)return r
    r.set([seg,row,half,2,hp,1,0],32)
    if(row){
      const raw=cycles[row-1]
      put(r,36,crc32(raw));r.set(raw.subarray(half*100,half*100+100),40)
      if(corrupt)r[40]^=1
    }
    return r
  }}
}
test('download two-part job packets, verify cross-cycle FIFO ticks and reject mismatches',async()=>{
  for(const hp of [1,2]){
    const wire=batchWire(hp)
    const result=await fetchBatch(new Controller(wire),127,1,ignore,new AbortController().signal)
    assert.equal(result.count,2);assert.equal(result.profile,hp)
    assert.equal(new TextDecoder().decode(result.bytes).trim().split('\n').length,20)
    for(const bad of [batchWire(hp,true),batchWire(hp,false,true)])
      await assert.rejects(fetchBatch(new Controller(bad),127,1,ignore,new AbortController().signal))
  }
  assert.equal(jobName(127),'J000007F')
  assert.throws(()=>jobPacket(1,2,{profile:0,cycles:10,repeat:0,tag:0}))
  const job=jobPacket(1,3,{profile:3,cycles:200,repeat:6,tag:1})
  assert.deepEqual([...job.slice(8,12)],[3,200,6,1])
})
test('local OTA check requires matching RBL length and both CRCs',async()=>{
  const b=new Uint8Array(159)
  b.set([82,66,76,0,2,1]);b.set(encoder.encode('app'),12)
  put(b,76,crc32(b.subarray(96)));put(b,84,2*1024*1024);put(b,88,b.length-96);put(b,92,crc32(b.subarray(0,92)))
  const digest=Buffer.from(await crypto.subtle.digest('SHA-256',b)).toString('hex')
  const info={version:262146,target:'INK-BK7258-462000-RBL1',bytes:b.length,file:'app_pack.rbl',sha256:digest}
  const manifest=new File([JSON.stringify(info)],'ota.json')
  const read=()=>inspectOTA([manifest,new File([b],info.file)])
  assert.equal((await read()).SHA256,digest)
  b[129]++
  await assert.rejects(read())
})

test('Replay is restricted to incomplete USB reads and offset-checked chunks',async()=>{
  for(let op=0;op<256;op++){
    assert.equal(canReplay(packet(op)),[0,3,5,8,12,17,18,20].includes(op))
    assert.equal(canReplay(Uint8Array.of(74,op)),op===0||op===3)
  }
  let calls=0
  const lost:Link={name:'lost',async exchange(){calls++;if(calls===2)return simulated(100);throw new ShortUsbFrame()},async close(){}}
  const card=new Controller(lost)
  assert.equal((await card.air()).seq,101)
  assert.equal(calls,2)
  await assert.rejects(card.action(0),ShortUsbFrame)
  assert.equal(calls,3)
  await assert.rejects(card.air(),ShortUsbFrame)
  assert.equal(calls,6)
})

test('display and keys: every field carries the last seen value and no write is replayed',()=>{
  const a=packet(0,20,1)
  assert.throws(()=>parsePanel(a))
  a[4]=1
  assert.equal(parsePanel(a).length,7)
  for(const [i,[,choices]] of panelFields.entries()){
    for(let x=0;x<choices.length;x++){
      const old=(x+1)%choices.length
      a[5+i]=old
      const q=panelRequest(i,x,parsePanel(a)[i])
      assert.deepEqual(Array.from(q.slice(0,12)),[68,2,5,i,x,old,0,0,73,67,80,49])
      assert.equal(canReplay(q),false)
    }
    a[5+i]=choices.length
    assert.throws(()=>parsePanel(a))
    assert.throws(()=>panelRequest(i,choices.length,0))
    a[5+i]=0
  }
  assert.throws(()=>panelRequest(7,1,0))
  assert.throws(()=>panelRequest(0,1,1))
})
