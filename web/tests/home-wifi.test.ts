import assert from 'node:assert/strict'
import {test} from 'node:test'
import {createHash,randomBytes} from 'node:crypto'
import {canReplay,Controller,hex,packet,parseSnapshot,put,ShortUsbFrame} from '../src/protocol'
import {homeAddress,homeCommand,homeStatus} from '../src/homeWifi'

test('only private IPv4 and explicit HTTP, no credentials or alternate numeric forms',()=>{
  for(const ip of ['10.0.2.20','192.168.2.2','172.16.1.1','172.31.1.1']){
    assert.equal(homeAddress(ip).address,ip+':8123')
    assert.equal(homeAddress('http://'+ip+':9000/').address,ip+':9000')
  }
  const credentials=new URL('http://10.0.0.1')
  credentials.username='example'
  credentials.password='invalid'
  for(const bad of ['','localhost','172.15.1.1','172.32.1.1','192.168.1.255','192.168.1.0',
    credentials.href,'10.1.1.1:0','10.1.1.1:65536','https://10.1.1.1','010.0.0.1',
    '10.0.0.1/w','10.0.0.1?key=x','0.0.0.0','10.257.3.1'])assert.throws(()=>homeAddress(bad))
})

test('never retry writing or removing a key, require explicit wired transport',async()=>{
  const code=randomBytes(32).toString('hex')
  for(let i=0;i<=255;i++)assert.equal(canReplay(packet(19,i,1)),i===0)
  let n=0
  const dev=new Controller({name:'network',exchange:async()=>{n++;throw new ShortUsbFrame()},close:async()=>{}})
  await assert.rejects(homeCommand(dev,'pair','10.2.3.1',code),/USB/)
  await assert.rejects(homeCommand(dev,'read'),/USB/)
  assert.equal(n,0)
  dev.link.wired=true
  for(const key of ['00'.repeat(32),'xy'.repeat(32),code.slice(0,63)])await assert.rejects(homeCommand(dev,'pair','10.2.3.1',key),/配对码/)
  await assert.rejects(homeCommand(dev,'pair','10.2.3.1',code))
  assert.equal(n,1)
})

test('D19 little-endian port and readback, suffix, acknowledgement and erasure',async()=>{
  const code=randomBytes(32)
  const id=createHash('sha256').update(code).digest().subarray(0,8)
  const saved=packet(0)
  put(saved,4,0x4001f)
  put(saved,16,(1<<27)|(1<<28)|(1<<29))
  const snapshot=parseSnapshot(saved)
  assert.ok(snapshot.homeWifi&&snapshot.homeReady&&snapshot.homeEnabled)
  let holding:Uint8Array|undefined,wrong=false
  const dev=new Controller({name:'device',wired:true,close:async()=>{},exchange:async q=>{
    holding=q
    const res=packet(0,19,1)
    assert.equal(q.length,192)
    assert.equal(q[1],19)
    if(q[2])assert.equal(hex(q.slice(44,48)),'49435731')
    if(q[2]===2)return res
    if(q[2]===1){
      assert.equal(hex(q.slice(4,12)),'0a000102bb1f0000')
      assert.equal(hex(q.slice(12,44)),code.toString('hex'))
    }
    res.set([1,q[2]?0:1,q[2]?0:3,0,10,0,1,2,187,31],4)
    res.set(id,16)
    if(wrong)res[16]^=1
    if(!q[2]){put(res,24,7);put(res,28,6);put(res,40,8952)}
    return res
  }})
  const config=await homeCommand(dev,'pair','10.0.1.2',code.toString('hex'))
  assert.ok(holding?.every(b=>!b))
  assert.equal(config.suffix,id.toString('hex').slice(-6).toUpperCase())
  assert.equal(config.enabled,false)
  const read=await homeCommand(dev,'read')
  assert.equal(read.last,8952);assert.equal(read.delivered,6);assert.equal(read.attempts,7)
  wrong=true
  await assert.rejects(homeCommand(dev,'pair','10.0.1.2',code.toString('hex')),/回读/)
  assert.ok(holding?.every(b=>!b))
  assert.equal((await homeCommand(dev,'clear')).ready,false)
  assert.throws(()=>homeStatus(new Uint8Array(192)))
})
