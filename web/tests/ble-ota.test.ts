import {test} from 'node:test'
import assert from 'node:assert/strict'
import {BleWire,negotiate} from '../src/link'
import {bleUpdate,inspectOTA} from '../src/ota'
import {crc32,encoder,put,hex} from '../src/protocol'

function wireWith(write:(data:Uint8Array)=>void,read:()=>Uint8Array){
  const characteristic={properties:{writeWithoutResponse:true},
    writeValueWithResponse:write,writeValueWithoutResponse:write,
    async readValue(){const a=read();return new DataView(a.buffer,a.byteOffset,a.byteLength)}}
  return new BleWire({gatt:{connected:true}} as BluetoothDevice,characteristic as unknown as BluetoothRemoteGATTCharacteristic)
}
for(const width of [20,244])test('GATT '+width+': gap repair, aligned offsets and final reply',async()=>{
  const data=Uint8Array.from({length:4112},(_,i)=>i%251)
  let tx=0,lose=true,next=0,stage=0,seq=300
  const wire=wireWith(f=>{
    if(f[0]){tx=f[0];return}
    if(f.length>width)throw new Error('MTU')
    assert.equal(f[1],tx)
    assert.equal(f[2]+256*f[3],seq)
    const at=f[4]+f[5]*256
    if(at!==next)return
    if(next>0&&lose){lose=false;return}
    assert.deepEqual(f.subarray(6),data.slice(at,at+f.length-6))
    next+=f.length-6
  },()=>{
    if(next===data.length){
      if(seq===300)return Uint8Array.of(0,85,tx,1,seq+1,(seq+1)>>8,0,0)
      const f=new Uint8Array(stage<2?20:14).fill(47)
      f[0]=tx;f[1]=stage++;return f
    }
    return Uint8Array.of(0,85,tx,1,seq,seq>>8,next,next>>8)
  })
  await wire.write(encoder.encode('IC20'),true)
  assert.equal(await wire.block(seq,data),false)
  next=0;seq++;lose=true
  assert.equal(await wire.block(seq,data),true)
  assert.deepEqual(await wire.read(48,800),new Uint8Array(48).fill(47))
  assert.equal(lose,false)
})

test('GATT never accepts progress belonging to a different record',async()=>{
  const wire=wireWith(()=>{},()=>Uint8Array.of(0,85,2,1,50,0,0,0))
  await wire.write(encoder.encode('IC21'),true)
  await assert.rejects(wire.block(0,new Uint8Array(4100)),/序号/)
})
async function fixture(){
  const data=Uint8Array.from({length:8401},(_,i)=>(i*39)&255)
  data.set([82,66,76,0,2,1]);data.set([97,112,112,0],12)
  put(data,76,crc32(data.subarray(96)));put(data,84,2*1024*1024);put(data,88,data.length-96);put(data,92,crc32(data.subarray(0,92)))
  const sha256=hex(new Uint8Array(await crypto.subtle.digest('SHA-256',data)))
  const fields={target:'INK-BK7258-462000-RBL1',file:'app_pack.rbl',version:0x40004,bytes:data.length,sha256}
  const pkg=await inspectOTA([new File([JSON.stringify(fields)],'ota.json'),new File([data],fields.file)])
  return {data,pkg}
}

for(const scenario of ['dry','apply','same','denied','cut','lost','changed'])test('Bluetooth OTA '+scenario,async()=>{
  const {data,pkg}=await fixture()
  const keys=await crypto.subtle.generateKey({name:'ECDH',namedCurve:'P-256'},false,['deriveBits'])
  const peer=await crypto.subtle.generateKey({name:'ECDH',namedCurve:'P-256'},false,['deriveBits'])
  const c=await negotiate(keys,new Uint8Array(await crypto.subtle.exportKey('raw',peer.publicKey)))
  let step=0,writes=0,got=0
  const iv=(first:number,phase=0,offset=0)=>{
    const a=new Uint8Array(12);a.set([first,phase]);new DataView(a.buffer).setUint32(8,offset);return a
  }
  const wire={
    async write(blob:Uint8Array){
      if(++writes===1){
        const a=await c.decrypt(blob,iv(67))
        assert.equal(a[0],85);assert.equal(a[1],scenario==='dry'?1:2)
        assert.equal(new DataView(a.buffer).getUint32(4),data.length)
        assert.equal(hex(a.slice(40,72)),pkg.SHA256)
      }else{
        assert.equal(step,2);assert.equal(got,data.length)
        assert.equal(hex(await c.decrypt(blob,iv(65))),pkg.SHA256)
      }
    },
    async block(seq:number,blob:Uint8Array){
      assert.equal(step,1);assert.equal(got,seq*4096)
      const a=await c.decrypt(blob,iv(68,0,got))
      assert.deepEqual(a,data.slice(got,got+4096));got+=a.length
      if(scenario==='cut')throw new Error('offline')
      return got===data.length||scenario==='denied'
    },
    async read(size:number){
      assert.equal(size,48)
      const stage=step++
      if(stage===2&&scenario==='lost')throw new Error('offline')
      const msg=new Uint8Array(32),fields=new DataView(msg.buffer)
      msg.set([73,75,85,49,stage,scenario==='denied'&&stage===1?6:0,1,1])
      fields.setUint32(8,scenario==='same'?0x40004:0x40003)
      fields.setUint32(12,data.length);fields.setUint32(16,3400*1024)
      return c.encrypt(msg,iv(82,stage))
    }
  }
  if(scenario==='changed')data[120]++
  const run=()=>bleUpdate(wire,async()=>c,data,pkg,scenario!=='dry',()=>{})
  if(scenario==='dry'||scenario==='apply'){
    const r=await run()
    assert.equal(r.Rebooting,scenario==='apply');assert.equal(r.Running,false)
    assert.equal(got,data.length)
  }else await assert.rejects(run(),scenario==='lost'?/勿重复/:/校验|更高|offline/)
  assert.equal(writes,scenario==='changed'?0:['apply','lost'].includes(scenario)?2:1)
})
