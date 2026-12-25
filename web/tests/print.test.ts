import {test} from 'node:test'
import assert from 'node:assert/strict'
import {Demo,simulated} from '../src/demo'
import {crc32,put,parseSnapshot,Controller,trialReady,ShortUsbFrame} from '../src/protocol'
import {makePhoto,previewLuma,validate} from '../src/media'
import {methods,raster,luminance,quarters,makePrint,readPrint,reprint,grayProof} from '../src/print'

test('480 × 800 BKG4 produces the same four bitmaps as the card and Android',()=>{
  const tones=Uint8Array.from({length:480*800},(_,i)=>{
    const x=i%480,y=Math.floor(i/480)
    return (((x*17+y*3+(x^y))%256)>>4)*17
  })
  const master=tones.slice()
  for(const [mode,hi,lo] of [[1,0xd57ce91a,0xeb0b1992],[2,0xe5cf4f51,0xee7c6920]]){
    const planes=grayProof(tones,mode)
    assert.equal(planes.length,96000)
    assert.equal(crc32(planes.subarray(0,48000)),hi)
    assert.equal(crc32(planes.subarray(48000)),lo)
    const full=previewLuma(planes,480,800,480,800)
    assert.deepEqual([...new Set(full)].sort((a,b)=>a-b),[0,85,170,255])
    assert.equal(previewLuma(planes,480,800,1,1)[0],Math.round(full.reduce((a,b)=>a+b,0)/full.length))
    assert.deepEqual(tones,master)
  }
  const deep=grayProof(tones,3)
  assert.equal(deep.length,192000)
  for(const [i,crc] of [0xd57ce91a,0x18b34476,0x6cec13eb,0x53220dd3].entries())
    assert.equal(crc32(deep.subarray(i*48000,(i+1)*48000)),crc)
  const colors=previewLuma(deep,480,800,480,800)
  assert.deepEqual([...new Set(colors)].sort((a,b)=>a-b),Array.from({length:16},(_,i)=>i*17))
  assert.equal(previewLuma(deep,480,800,1,1)[0],Math.round(colors.reduce((a,b)=>a+b,0)/colors.length))
  assert.deepEqual(tones,master)
  assert.throws(()=>grayProof(tones,4))
  assert.throws(()=>grayProof(tones,0))
  assert.throws(()=>grayProof(tones.subarray(1),2))
  const crc=[0xb6dc47fb,0x7a2529c3,0x87d0bfbe,0xda4a5161]
  for(const [k,method] of methods.entries()){
    const b=makePrint(tones,method)
    const art=readPrint(validate(1,b))
    assert.equal(b[12],k+1)
    assert.equal(b.length,192016)
    assert.equal(art.method,method)
    assert.deepEqual(art.tones,tones)
    assert.equal(crc32(art.pixels),crc[k])
    assert.equal(crc32(readPrint(b,'solid').pixels),crc[3])
  }
  const mono=makePhoto(raster(tones,480,800,'bayer'))
  assert.equal(crc32(readPrint(mono,'dither').pixels),crc[1])
  const b=makePrint(tones,'atkinson')
  for(let i=0;i<20;i++){
    const q=b.slice();q[i]^=128
    assert.throws(()=>validate(1,q))
  }
  for(const x of [0,5,255]){
    const q=b.slice();q[12]=x;put(q,8,crc32(q.subarray(12)))
    assert.throws(()=>validate(1,q))
  }
  assert.throws(()=>readPrint(b.subarray(0,b.length-1)))
  assert.deepEqual(Array.from(luminance(new Uint8ClampedArray([0,0,0,0,0,0,0,255,255,0,0,255]))),[255,0,54])
  for(const method of methods){
    const blank=raster(new Uint8Array(7*3).fill(255),7,3,method)
    assert.deepEqual([...blank],[255,255,255])
    assert.equal(raster(Uint8Array.of(0),1,1,method)[0],127)
  }
})
test('BKG4 has one editable master, smooth gradients and an exact line-art split',()=>{
  const tones=Uint8Array.from({length:480*800},(_,i)=>Math.floor(i/480)%256)
  const packed=makePrint(tones,'dither')
  const decoded=readPrint(packed).tones!
  for(let y=0;y<800;y++){
    let error=0
    for(let x=0;x<480;x++){
      const i=y*480+x
      if(tones[i]%17===0)assert.equal(decoded[i],tones[i])
      assert.equal(decoded[i]>=128,tones[i]>=128)
      error+=decoded[i]-tones[i]
    }
    if(y%256<=119||y%256>=136)assert.ok(Math.abs(error)<=16)
  }
  assert.deepEqual(makePrint(decoded,'dither'),packed)
  for(const m of methods)assert.deepEqual(makePrint(tones,m).subarray(16),packed.subarray(16))
})
test('signed decimetres and legacy fallback, packed photo transfer and remote presentation',async()=>{
  const raw=simulated(4)
  put(raw,140,-328);put(raw,56,-33)
  assert.equal(parseSnapshot(raw).height,-32.8)
  raw[135]=0;put(raw,16,63)
  assert.equal(parseSnapshot(raw).canPrint,false)
  assert.equal(parseSnapshot(raw).height,-33)
  const dev=new Controller(new Demo())
  const b=makePrint(new Uint8Array(384000).fill(85),'bayer')
  await dev.transfer(1,5,b,()=>{})
  assert.deepEqual(await dev.transfer(1,5,null,()=>{}),b)
  await assert.rejects(dev.action(21,17))
  await dev.action(11,5)
  for(const style of [0,1,2,3])for(const method of [0,1,2,3,4]){
    await dev.action(21,style*16+method)
    const a=await dev.air()
    assert.ok(a.canPrint);assert.equal(a.view,2)
    assert.equal(a.frameStyle,style);assert.equal(a.frameTone,method)
  }
  for(const v of [5,64,255])await assert.rejects(dev.action(21,v))
})

test('still levels, photo framing and jacket capability are independent of BKG4',async()=>{
  const raw=simulated(1)
  raw[135]=1
  assert.ok(parseSnapshot(raw).canPrint)
  assert.equal(parseSnapshot(raw).canGray,false)
  raw[135]=0xff
  assert.equal(parseSnapshot(raw).canGray,false)
  raw[64]=3;raw[135]=3|64|128|(1<<2)|(2<<4)
  const a=parseSnapshot(raw)
  assert.ok(a.canGray&&a.grayCover&&a.grayShown)
  assert.equal(a.frameGray,1);assert.equal(a.bookGray,2)
  const d=new Controller(new Demo())
  await assert.rejects(d.action(23,1))
  await d.action(1)
  await d.action(23,1)
  assert.equal((await d.air()).grayShown,false)
  for(const frame of [0,1,2,3]){
    await d.action(23,16|(frame<<2)|2)
    const t=await d.air()
    assert.equal(t.frameStyle,frame);assert.equal(t.frameGray,2)
    assert.ok(t.grayShown)
  }
  for(const v of [3,4,16,19,32,254])await assert.rejects(d.action(23,v))
  await d.action(21,17)
  assert.equal((await d.air()).frameGray,0)
})

test('dot previews preserve coverage at odd scales and skip padding bits',()=>{
  const dots=Uint8Array.from({length:60*800},(_,i)=>Math.floor(i/60)%2?0xaa:0x55)
  const original=dots.slice()
  for(const [width,height] of [[240,400],[127,211],[87,145],[211,351],[113,183],[1,1]]){
    const gray=previewLuma(dots,480,800,width,height)
    assert.equal(gray.length,width*height)
    assert(Math.abs(gray.reduce((s,g)=>s+g,0)/gray.length-127.5)<=0.5)
    assert(gray.every(v=>v>=110&&v<=145))
  }
  assert.deepEqual(dots,original)
  const b=Uint8Array.of(0x9f,0x7f)
  assert.deepEqual([...previewLuma(b,3,2,3,2)],[255,0,0,0,255,255])
  assert.deepEqual([...previewLuma(b,3,2,2,2)],[170,0,85,255])
  assert.throws(()=>previewLuma(b,3,2,4,2))
})

test('reopen a packed photo, compare then export without applying contrast twice',()=>{
  const file=makePrint(Uint8Array.from({length:480*800},(_,i)=>i&255),'atkinson')
  const master=readPrint(file)
  const selection=reprint(master,1,'bayer',true)
  assert.equal(selection.method,'bayer')
  assert.deepEqual(selection.tones,master.tones)
  assert.notDeepEqual(selection.pixels,master.pixels)
  assert.notDeepEqual(reprint(master,1.5,'solid',true).tones,master.tones)
  const restored=reprint(master,1,'atkinson',true)
  assert.deepEqual(makePrint(restored.tones!,restored.method!),file)
  const legacy=readPrint(makePhoto(restored.pixels))
  assert.equal(reprint(legacy,1,'solid',true),legacy)
  assert.equal(reprint(master,1,'solid',false).method,undefined)
})

test('four source samples, transparent white, odd output width and no early contrast clipping',()=>{
  const bits=new Uint8ClampedArray(3*16)
  for(let i=0;i<12;i++){
    bits[i*4+3]=i%6===0||i%6===1&&i<6?0:255
    if(i%6>3)bits.fill(i%2?255:0,i*4,i*4+3)
  }
  assert.deepEqual([...quarters(bits,3,1)],[191,0,128])
  assert.deepEqual([...quarters(bits,3,1,2)],[254,0,128])
  assert.throws(()=>quarters(bits.subarray(1),3,1))
})

test('the 16-level one-shot checks source, USB and version, never resends a lost write',async()=>{
  const raw=simulated(1)
  put(raw,4,0x4001a)
  raw[64]=1;raw[65]=2;raw[76]=2;raw[77]=3;raw[135]=3
  let commands=0,lose=false
  const dev=new Controller({name:'local test',close:async()=>{},async exchange(q){
    if(q[1]===0)return raw.slice()
    assert.deepEqual(Array.from(q.slice(0,4)),[68,1,23,35])
    commands++
    if(lose)throw new ShortUsbFrame()
    const reply=q.slice();reply[1]=0;reply[2]=1;reply[3]=1;return reply
  }})
  const still=parseSnapshot(raw)
  assert.ok(trialReady(still))
  for(const [i,v] of [[20,0],[76,1],[64,0],[65,5],[133,3],[124,4],[4,25]]){
    const original=raw[i]
    raw[i]=v
    await assert.rejects(dev.preview16(still))
    raw[i]=original
  }
  assert.equal(commands,0)
  const legacy=await dev.preview16(still,async ms=>{
    assert.ok(ms>6000&&ms<=6600);raw[135]=0x8f
  })
  assert.equal(legacy.frameGray,3)
  raw[135]=3
  assert.equal(commands,1)
  lose=true
  await assert.rejects(dev.preview16(still),ShortUsbFrame)
  assert.equal(commands,2)
  raw[135]=0x8f
  assert.equal(parseSnapshot(raw).frameGray,3)
  assert.equal(trialReady(parseSnapshot(raw)),false)
  raw[135]=15
  assert.equal(parseSnapshot(raw).canGray,false)
  raw[64]=3;raw[65]=0;raw[135]=67
  assert.ok(trialReady(parseSnapshot(raw)))
  raw[135]=0xf3
  assert.equal(parseSnapshot(raw).bookGray,3)
  put(raw,4,0x40019)
  assert.equal(parseSnapshot(raw).canGray,false)
})

test('fast still returns on confirmed D0, permits one late read and never repeats D1',async()=>{
  const trial=async(page:number,view:number,late:boolean,edit?:(r:Uint8Array)=>void)=>{
    const raw=simulated(1),photo=page===1
    put(raw,4,0x4001b);put(raw,60,50000)
    raw[64]=page;raw[65]=view;raw[76]=2;raw[77]=3;raw[135]=photo?3:0x43
    const route:number[]=[],times:number[]=[]
    const dev=new Controller({name:'test',close:async()=>{},async exchange(q){
      route.push(q[1])
      if(q[1]===0)return raw.slice()
      assert.deepEqual(Array.from(q.slice(0,4)),[68,1,23,35])
      const ok=q.slice();ok[1]=0;ok[2]=1;ok[3]=1;return ok
    }})
    const done=dev.preview16(parseSnapshot(raw),async ms=>{
      times.push(ms)
      if(photo)raw[65]=2
      if(!late||times.length>1)raw[135]=photo?0x8f:0xf3
      edit?.(raw)
    })
    if(edit||view===47)await assert.rejects(done)
    else assert.equal((await done).grayShown,true)
    if(view===47){assert.deepEqual(route,[0]);return}
    assert.deepEqual(route,late?[0,1,0,0]:[0,1,0])
    const expected=photo?3300:2800
    assert.ok(times[0]<=expected&&times[0]>expected-500)
    if(late)assert.ok(times[1]>6000&&times[1]<=6600)
  }
  for(const [page,view] of [[1,0],[1,41],[1,2],[3,0],[3,45]]){
    await trial(page,view,false)
    await trial(page,view,true)
  }
  for(const offset of [4,20,60,64,65,124,183,188])await trial(3,0,false,q=>{q[offset]=offset===60||offset===20?0:q[offset]+1})
  for(const offset of [76,133,134])await trial(1,2,false,q=>{q[offset]++})
  await trial(3,47,false)
})
