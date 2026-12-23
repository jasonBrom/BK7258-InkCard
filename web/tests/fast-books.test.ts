import test from 'node:test'
import assert from 'node:assert/strict'
import {Controller,FILE_WINDOW,MAX_ORIGINAL,crc32,packet,put,u32,type Link} from '../src/protocol'
import {bleFile} from '../src/fileWire'
import {trackTransfer} from '../src/progress'
import {nativeLink} from '../src/desktop'

const size=3215642
function board(){
  const raw=Uint8Array.from({length:size},(_,i)=>i%251)
  const log:number[]=[],windows:number[]=[]
  let pos=0
  const link:Link={
    name:'mock',async close(){},
    async exchange(q){
      log.push(q[1])
      const a=packet(0,q[1],1)
      if(q[1]===10)return a
      assert.deepEqual([q[2],q[3]],[10,2])
      assert.equal(u32(q,8),size)
      if(q[1]===4){
        assert.equal(q[5],1)
        assert.equal(u32(q,12),crc32(raw))
        a.set([66,52,75,49,1],16)
      }else if(q[1]===16){
        assert.equal(pos,u32(q,4))
      }else{assert.equal(q[1],6);assert.equal(pos,size)}
      a.set(q.subarray(8,16),8);put(a,4,pos);return a
    },
    async push(h,data,progress){
      assert.deepEqual([...h.slice(0,4)],[66,5,10,2])
      assert.equal(u32(h,4),pos);assert.equal(u32(h,16),data.length)
      assert.ok(data.length<=FILE_WINDOW)
      assert.deepEqual(data,raw.subarray(pos,pos+data.length))
      windows.push(data.length);pos+=data.length;progress(pos,size)
    },
  }
  const book=new Blob([raw])
  book.arrayBuffer=async()=>{throw Error('whole book read')}
  return {link,log,windows,book}
}
test('3,215,642 B book uses 13 windows, no D5, 13 readbacks and one commit',async()=>{
  const {link,log,windows,book}=board()
  await new Controller(link).uploadOriginal(10,2,book,()=>{})
  assert.deepEqual(log,[4,...Array(13).fill(16),6])
  assert.deepEqual(windows,[...Array(12).fill(FILE_WINDOW),size%FILE_WINDOW])
})
test('cancellation, missing capability and bad D16 stop without publishing',async()=>{
  for(const reason of ['abort','old','bad']){
    const {link,log,book}=board()
    const original=link.exchange
    link.exchange=async q=>{
      const r=await original(q)
      if(q[1]===4&&reason==='old')r[16]=0
      if(q[1]===16&&reason==='bad')r[4]++
      return r
    }
    const abort=new AbortController()
    await assert.rejects(new Controller(link).uploadOriginal(10,2,book,n=>{
      if(reason==='abort'&&n>0)abort.abort()
    },abort.signal))
    assert.equal(log.at(-1),10);assert.ok(!log.includes(6)&&!log.includes(5))
  }
  const {link,log}=board()
  await assert.rejects(new Controller(link).uploadOriginal(10,2,{size:MAX_ORIGINAL+1} as Blob,()=>{}))
  assert.equal(log.length,0)
})
test('web BLE uses 4 KiB blocks and absolute offsets on subsequent windows',async()=>{
  const base=FILE_WINDOW,n=FILE_WINDOW-1
  const q=packet(5,10,0);q[0]=66;put(q,4,base);put(q,8,n+base);put(q,16,n)
  for(const mode of ['ok','bad','early']){
    let seq=0,phase=0
    const fake={
      async read(){
        const ack=new Uint8Array(32);ack.set([73,67,70,49,phase])
        new DataView(ack.buffer).setUint32(8,base+(phase?n:0)+(mode==='bad'?1:0))
        phase++;return ack
      },
      async write(h:Uint8Array){assert.equal(h,q)},
      async block(k:number,d:Uint8Array){
        assert.equal(k,seq++);assert.equal(d.length,k===63?4095:4096)
        return mode==='early'||k===63
      }
    }
    const cipher={
      async encrypt(d:Uint8Array,iv?:Uint8Array){
        if(iv){assert.equal(iv[0],66);assert.equal(new DataView(iv.buffer).getUint32(8),base+4096*seq)}
        return d
      },
      async decrypt(d:Uint8Array,iv?:Uint8Array){assert.equal(iv?.[0],70);assert.equal(iv?.[1],phase-1);return d}
    }
    const result=bleFile(fake,async()=>cipher,q,new Uint8Array(n),()=>{})
    if(mode==='ok'){await result;assert.equal(seq,64);assert.equal(phase,2)}
    else await assert.rejects(result)
  }
})
test('native bridge receives only one window per call with original header',async()=>{
  const {link,book}=board()
  let windows=0
  ;(globalThis as any).window={mygo:{async call(op:string,...args:any[]){
    if(op==='Bridge.Frame')return Buffer.from(await link.exchange(new Uint8Array(Buffer.from(args[0],'hex')))).toString('hex')
    assert.equal(op,'Bridge.FileWindow');assert.equal(args[1].length,40)
    windows++
    await link.push!(new Uint8Array(Buffer.from(args[1],'hex')),new Uint8Array(Buffer.from(args[2],'base64')),()=>{})
    return true
  }}}
  try{
    const dev=new Controller(nativeLink({method:'bluetooth',slot:1,target:'InkCard'}))
    await dev.uploadOriginal(10,2,book,()=>{});assert.equal(windows,13)
  }finally{delete (globalThis as any).window}
})
test('avoid a multi-hour estimate from two 176-byte packets',()=>{
  const tick=trackTransfer()
  tick(0,size,0);tick(176,size,3650)
  assert.equal(tick(352,size,7690)?.estimate,'正在测速…')
  assert.equal(tick(65536,size,10000)?.speed,'6.4 KiB/s')
})
