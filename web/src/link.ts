import {bleUpdate} from './ota'
import {bleFile} from './fileWire'
import {Link,check,concat,delay,encoder,hex,str,unhex,DeviceError,ShortUsbFrame} from './protocol'

// One non-extractable controller key per browser profile. Only the public
// point is sent to the card. Comparison codes and measurements are transient.
const keyName='inkcard-controller'
export const SERVICE='52a80000-6386-45a5-94a2-a768b77e55b1'
export const CHANNEL='52a80008-6386-45a5-94a2-a768b77e55b1'
export type Method='serial'|'bluetooth'|'wifi'
export type Config={method:Method, pair:boolean, slot:number, target:string}
export type ProgressUpdate=(code:string)=>void
type Store={keys:CryptoKeyPair,slot:number}
async function openDB(){
  return new Promise<IDBDatabase>((resolve,reject)=>{
    const db=indexedDB.open(keyName,1)
    db.onupgradeneeded=()=>db.result.createObjectStore('local')
    db.onsuccess=()=>resolve(db.result)
    db.onerror=()=>reject(db.error)
  })
}
async function localKeys(save?:Store) {
  const db=await openDB()
  try {
    return await new Promise<Store|undefined>((resolve,reject)=>{
      const trx=db.transaction('local',save?'readwrite':'readonly')
      const st=trx.objectStore('local')
      const req=save?st.put(save,'station'):st.get('station')
      trx.oncomplete=()=>resolve(save??req.result)
      trx.onabort=()=>reject(new Error('当前浏览器无法保存本地配对，请关闭隐私模式重试'))
    })
  } finally {db.close()}
}
export async function remembered(){
  const pair=await localKeys()
  return pair?.slot??-1
}
export async function clearBrowserKey(){
  const db=await openDB()
  try {
    await new Promise<void>((resolve,reject)=>{
      const tx=db.transaction('local','readwrite')
      tx.objectStore('local').delete('station')
      tx.oncomplete=()=>resolve()
      tx.onabort=()=>reject(new Error('未能移除本地配对'))
    })
  } finally {db.close()}
}
const curve={name:'ECDH',namedCurve:'P-256'}
const nonce=(v:number)=>{const a=new Uint8Array(12);a[0]=v;return a}
export async function negotiate(keys:CryptoKeyPair,point:Uint8Array,show?:ProgressUpdate) {
  const sub=crypto.subtle
  const remote=await sub.importKey('raw',point,curve,false,[])
  const shared=new Uint8Array(await sub.deriveBits({name:'ECDH',public:remote},keys.privateKey,256))
  const own=new Uint8Array(await sub.exportKey('raw',keys.publicKey))
  const digest=(n:number)=>sub.digest('SHA-256',concat(Uint8Array.of(n),shared,own,point))
  if(show)show(String(new DataView(await digest(1)).getUint32(0)%1000000).padStart(6,'0'))
  const h=await sub.importKey('raw',await digest(2),{name:'HMAC',hash:'SHA-256'},false,['sign'])
  shared.fill(0)
  const seal=await sub.sign('HMAC',h,encoder.encode('InkCard/Music/1'))
  const key=await sub.importKey('raw',seal,'AES-GCM',false,['encrypt','decrypt'])
  return {
    async encrypt(raw:Uint8Array,iv=nonce(67)) {return new Uint8Array(await sub.encrypt({name:'AES-GCM',iv},key,raw))},
    async decrypt(raw:Uint8Array,iv=nonce(83)) {
      try{return new Uint8Array(await sub.decrypt({name:'AES-GCM',iv},key,raw))}
      catch {throw new Error('无法验证设备应答，请核对授权槽位和卡片')}
    },
  }
}
export interface Wire {
  write(buf:Uint8Array,welcome:boolean):Promise<void>
  read(length:number,timeout:number):Promise<Uint8Array>
  close():Promise<void>
}
class SerialWire implements Wire {
  private buffer=''
  private stopped=false
  private reader:ReadableStreamDefaultReader<Uint8Array>
  private writer:WritableStreamDefaultWriter<Uint8Array>
  private loop:Promise<void>
  constructor(private port:SerialPort){
    this.reader=port.readable!.getReader()
    this.writer=port.writable!.getWriter()
    this.loop=this.pump()
  }
  async pump(){
    const decoder=new TextDecoder()
    try{
      while(!this.stopped){
        const {done,value}=await this.reader.read()
        if(done)break
        this.buffer=(this.buffer+decoder.decode(value,{stream:true})).slice(-16384)
      }
    }catch{/* disconnect is reported to the pending reader */}
    finally{this.stopped=true;this.reader.releaseLock()}
  }
  async write(data:Uint8Array,welcome:boolean){
    const send=async(text:string)=>{
      await this.writer.write(encoder.encode(text+'\r\n'));await delay(46)
    }
    if(welcome){
      this.buffer=''
      await send('')
      const code=str(data.slice(0,4))
      if(code==='IC2P')for(let pos=0;pos<65;pos+=32)
        await send('ap_cmd inkmu.p'+pos/32+hex(data.subarray(pos+4,pos+36)))
      await send('ap_cmd inkmu.h'+code[3].toLowerCase())
    }else for(let p=0;p<data.length;p+=32)await send('ap_cmd inkmu.'+p/32+hex(data.subarray(p,p+32)))
  }
  async read(n:number,timeout:number){
    const end=performance.now()+timeout
    const received=new Uint8Array(n),seen=new Set<number>()
    const type=n===69?'H':'R'
    while(performance.now()<end){
      if(this.stopped)throw new Error('USB 已断开')
      const parts=this.buffer.split('\n');this.buffer=parts.pop()||''
      for(const line of parts)for(const match of line.matchAll(/IK([HR])([0-6])=([0-9a-f]+)/g)){
        const offset=Number(match[2])*32
        if(match[1]!==type||offset>=n||match[3].length!==Math.min(n-offset,32)*2)continue
        const x=unhex(match[3])
        if(seen.has(offset))check(x.every((v,i)=>received[i+offset]===v),'USB 分片冲突')
        received.set(x,offset);seen.add(offset)
        if(seen.size===Math.ceil(n/32))return received
      }
      await delay(12)
    }
    throw new ShortUsbFrame('卡片未完整应答。首次连接请在卡片的设置里打开「设备管理」，已配对请检查槽位')
  }
  async close(){
    if(!this.stopped)await this.reader.cancel().catch(()=>{})
    await this.loop
    this.writer.releaseLock()
    await this.port.close().catch(()=>{})
  }
}
export class BleWire implements Wire {
  private id=1
  private pending?:Uint8Array
  private width=244
  private reliable=false
  constructor(private device:BluetoothDevice,private char:BluetoothRemoteGATTCharacteristic){}
  async write(buf:Uint8Array,welcome:boolean) {
    if(welcome)this.id=this.id%255+1
    for(let i=0;i<buf.length;i+=18) {
      const v=concat(Uint8Array.of(this.id,i/18),buf.subarray(i,i+18))
      await this.char.writeValueWithResponse(v)
    }
  }
  private async part(){
    if(this.pending){const p=this.pending;this.pending=undefined;return p}
    const v=await this.char.readValue()
    return new Uint8Array(v.buffer,v.byteOffset,v.byteLength)
  }
  async block(seq:number,data:Uint8Array){
    let pos=0,loss=0
    const end=performance.now()+42000
    while(performance.now()<end){
      while(pos<data.length){
        const body=data.subarray(pos,pos+this.width-6)
        const frame=concat(Uint8Array.of(0,this.id,seq,seq>>8,pos,pos>>8),body)
        try{
          if(this.reliable||!this.char.properties.writeWithoutResponse)await this.char.writeValueWithResponse(frame)
          else await this.char.writeValueWithoutResponse(frame)
        }catch(e){
          // Browsers do not expose the negotiated MTU. A shorter retry at
          // the same position is idempotent, including a lost write result.
          if(this.width===20||!this.device.gatt?.connected)throw e
          this.width=20;this.reliable=true;break
        }
        pos+=body.length
      }
      const a=await this.part()
      if(!a.length||(a.length===2&&!a[0]&&!a[1])){await delay(12);continue}
      if(a[0]===this.id){this.pending=a;return true}
      check(a.length===8&&!a[0]&&a[1]===85&&a[2]===this.id&&a[3]===1,'蓝牙进度不匹配')
      const next=a[4]+256*a[5],have=a[6]+256*a[7]
      if(next===seq+1&&!have)return false
      check(next===seq&&have<=data.length,'蓝牙分块序号不符')
      if(have===data.length){pos=have;await delay(8);continue}
      check(++loss<=12,'连续丢包，请靠近卡片重试')
      pos=have
      if(loss>=3){this.width=20;this.reliable=true}
      await delay(20)
    }
    throw new Error('蓝牙传输超时，请保持网页在前台')
  }
  async read(length:number,timeout:number) {
    const end=performance.now()+timeout
    const out=new Uint8Array(length)
    for(let i=0;i<length;){
      check(performance.now()<end,'蓝牙应答超时，请重新在卡片上开启设备管理')
      const part=await this.part()
      if(!part.length||part[0]===0){await delay(38);continue}
      check(part[0]===this.id&&part[1]*18===i&&part.length===2+Math.min(18,length-i),'蓝牙数据不连续，请重新连接')
      out.set(part.subarray(2),i);i+=part.length-2
    }
    return out
  }
  async close(){this.device.gatt?.disconnect()}
}
export async function openWire(method:Method):Promise<Wire> {
  if(method==='serial'){
    check(navigator.serial,'请用支持 Web Serial 的桌面版 Chrome 或 Edge 打开')
    const port=await navigator.serial.requestPort({filters:[{usbVendorId:0x1a86,usbProductId:0x55d3}]})
    try{
      await port.open({baudRate:115200,bufferSize:8192})
      await port.setSignals({dataTerminalReady:false,requestToSend:false})
      return new SerialWire(port)
    }catch(err){await port.close().catch(()=>{});throw err}
  }
  check(method==='bluetooth'&&navigator.bluetooth,'请使用支持 Web Bluetooth 的浏览器，或 Windows 客户端')
  const device=await navigator.bluetooth.requestDevice({filters:[{services:[SERVICE],name:'InkCard'}]})
  try{
    const server=await device.gatt!.connect()
    const service=await server.getPrimaryService(SERVICE)
    const char=await service.getCharacteristic(CHANNEL)
    return new BleWire(device,char)
  }catch(err){device.gatt?.disconnect();throw err}
}
export async function connectWeb(config:Config,show:ProgressUpdate):Promise<Link>{
  check(window.isSecureContext && crypto.subtle, '请使用 HTTPS 或本机回环地址')
  // Request the serial port / BLE device directly on the click gesture.
  const wire=await openWire(config.method)
  try{
    let stored=await localKeys()
    check(config.pair || stored,'这个浏览器还未授权，请先选择首次配对')
    if(!stored) {
      stored={keys:await crypto.subtle.generateKey(curve,false,['deriveBits']) as CryptoKeyPair,slot:-1}
      // Verify durable storage before asking the owner to spend a slot.
      await localKeys(stored)
    }
    const keys=stored.keys
    let slot=config.slot
    const begin=async(pair:boolean)=>{
      const magic=encoder.encode(pair?'IC2P':'IC2'+slot)
      await wire.write(pair?concat(magic,new Uint8Array(await crypto.subtle.exportKey('raw',keys.publicKey))):magic,true)
      const welcome=await wire.read(69,7500)
      check(magic.every((v,i)=>welcome[i]===v),'授权通道不匹配')
      return negotiate(keys,welcome.subarray(4),pair?show:undefined)
    }
    const session=async(q:Uint8Array,pair=false)=>{
      const session=await begin(pair)
      await wire.write(await session.encrypt(q),false)
      return session.decrypt(await wire.read(208,pair?72500:q[0]===68&&(q[1]===6||q[1]===7||q[1]===13||q[1]===16||q[1]===1&&[15,19,20,22].includes(q[2]))?96000:15000))
    }
    if(config.pair){
      const request=new Uint8Array(192);request.set(encoder.encode('PAIR-LINK-2'))
      const a=await session(request,true)
      check(a[0]===80 && a[2]<=3,'未收到正确的配对应答')
      if(a[1])throw new DeviceError(a[1])
      slot=a[2];await localKeys({slot,keys});show('')
    }else check(slot>=0 && slot<=3,'请选择上次授权的槽位')
    const update:Link['update']=wire instanceof BleWire?
      (data,pack,install,progress)=>bleUpdate(wire,()=>begin(false),data,pack,install,progress):undefined
    const push:Link['push']=wire instanceof BleWire?
      (header,bytes,progress)=>bleFile(wire,()=>begin(false),header,bytes,progress):undefined
    return {update,push,wired:config.method==='serial',name:(config.method==='serial'?'USB':'蓝牙')+' · 槽位 '+(slot+1),exchange:q=>session(q),close:()=>wire.close()}
  }catch(e){await wire.close();throw e}
}
