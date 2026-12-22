// The firmware interface is little endian. Each request is exactly one
// authenticated 192-byte record. Telemetry has validity bits, never fill
// unavailable sensor outputs with zero.
export const ID = {photo:1, book:2, cover:3, game:4, nfc:5, model:6, air:7, climate:8} as const
export type Type = typeof ID[keyof typeof ID]
export const CHUNK = 176
export const LIMIT = [0,48012,2*1024*1024,19420,256,48,2141,4*1024*1024,4*1024*1024]
export const labels = ['空气质量','我的相框','小智助手','电子书','气体识别','连接状态','游戏','功能与设置']
export const pageFor = (page:number,view:number) =>
  view===25?'海拔计':view===1?'空气趋势':view===36?'Home Assistant':view===37?'设备管理':view===38?'等待确认':view===7?'设置':labels[page]||'未知页面'
export const errors = [
  '', '设备正忙，请退出当前操作并回到空气主页', '参数与固件不匹配', '没有检测到 TF 卡',
  '指定文件不存在', '内容、长度或 CRC 校验未通过', 'TF 卡读写失败，检查空间与文件系统',
  '卡片或传输已变化，请重新读取文件列表', '供电不足，请接入 USB 并重试',
  '需要在卡片上确认，或先把小智切换到按键模式', '卡片暂存空间不足', '参数超出范围',
  '设备操作超时，请先核对结果', '已授权 4 个客户端，请在卡片上管理授权',
  '当前版本不支持此操作', '文件已经存在，或其他客户端正在传输',
]
export class ShortUsbFrame extends Error {}
export function canReplay(q:Uint8Array){
  return q[0]===68&&[0,3,5,8].includes(q[1])||q[0]===74&&(q[1]===0||q[1]===3)
}
export class DeviceError extends Error {
  constructor(public code:number, text?:string) { super(text??errors[code]??'卡片拒绝操作（'+code+'）') }
}
export function check(ok:unknown, why:string):asserts ok { if(!ok)throw new Error(why) }
export const encoder = new TextEncoder()
export const decoder = new TextDecoder()
export function packet(op:number,type=0,slot=0) {
  const q=new Uint8Array(192)
  q.set([68,op,type,slot])
  return q
}
export function put(q:Uint8Array,off:number,x:number) { new DataView(q.buffer,q.byteOffset,q.byteLength).setUint32(off,x,true);return q }
export function u32(q:Uint8Array,off:number) {return new DataView(q.buffer,q.byteOffset,q.byteLength).getUint32(off,true)}
export function u16(q:Uint8Array,off:number) {return q[off]+q[off+1]*256}
export function str(q:Uint8Array) { const i=q.indexOf(0);return decoder.decode(i<0?q:q.subarray(0,i)) }
const table=Uint32Array.from({length:256},(_,x)=> {
  for(let i=0;i<8;i++)x=x&1?0xedb88320^(x>>>1):x>>>1
  return x
})
export function crc32(q:Uint8Array){
  let x=0xffffffff
  for(const y of q)x=(x>>>8)^table[(x^y)&255]
  return (x^0xffffffff)>>>0
}
export function hex(q:Uint8Array){return Array.from(q,b=>b.toString(16).padStart(2,'0')).join('')}
export function unhex(s:string){check(s.length%2===0 && /^[0-9a-f]+$/i.test(s),'数据帧损坏')
  return Uint8Array.from(s.match(/../g)!,t=>parseInt(t,16))}
export function concat(...buffers:Uint8Array[]) {
  const out=new Uint8Array(buffers.reduce((a,b)=>a+b.length,0))
  let n=0
  for(const b of buffers){out.set(b,n);n+=b.length}
  return out
}
export const version=(v:number)=>[v>>>16,v>>>8&255,v&255].join('.')
export const code=(v:number)=>v.toString(16).toUpperCase().padStart(8,'0')
export function parseSnapshot(a:Uint8Array) {
  const n=(x:number)=>u32(a,x), s=(x:number)=>n(x)|0
  const flags=n(16),valid=(bit:number)=>!!(flags & (1<<bit)) && n(12)<20000
  const v=(bit:number,x:number,divisor=1)=>valid(bit)?s(x)/divisor:null
  check(n(4)>>>16===4 && a[64]<8, '需要山岚 4.x 显示固件')
  return {
    firmware:version(n(4)),seq:n(8),age:n(12),flags,usb:!!(n(20)&1),charging:(n(20)&3)===3,
    mv:n(24),temperature:v(0,28,100),humidity:v(0,32,100),pressure:v(0,36,100),
    gas:v(1,40,1000),iaq:v(2,44,10),tvoc:v(3,48),eco2:v(4,52),height:v(5,56),
    uptime:n(60),page:a[64],view:a[65],focus:a[66],accuracy:a[67],beacon:!!a[68],voice:a[69],
    reference:a[70],owners:a[71],qnh:n(72),photo:a[76],photos:a[77],airOnly:!!a[78],
    confirm:a[79],ownerScreen:a[181],ip:str(a.subarray(80,96)),trim:[96,100,104,108].map(s),
    bookPage:n(112),bookPages:n(116),builtin:n(120),epoch:n(124),localHeight:s(128)/10,
    model:{state:a[132],id:n(136),label:str(a.subarray(144,176)),complete:a[176],votes:a[177],best:a[178],classes:a[179],error:a[180]},
    paused:!!(flags&64),running:!!(flags&128),online:!!(flags&256),direct:!!(flags&8192),checkHeight:!!(flags&512),
    at:Date.now(),
  }
}
export type Air=ReturnType<typeof parseSnapshot>
export const jobStates=['空闲','已排队','采集中','批次间恢复','已完成','已停止','已中止']
export const jobReasons=['','计划参数不支持','请回到空气主页，等待传感器恢复','请插入 TF 卡','电量不足或电压无效','TF 写入失败','任务校验失败','已停止','有效周期不足','读取超时','未找到任务','编号已存在','批次等待超时']
export const hpNames=['','HP-354','HP-501','两条曲线轮换']
export const jobName=(id:number)=>id?'J'+code(id).slice(1):'—'
export type Plan={profile:number,cycles:number,repeat:number,tag:number}
export function jobPacket(op:number,id=0,plan?:Plan) {
  const q=packet(op)
  q[0]=74;put(q,4,id);q.set(encoder.encode('INKJOB01'),176)
  if(plan) {
    check(Number.isInteger(id) && id>0 && id<0x10000000 && Object.values(plan).every(Number.isInteger) &&
      plan.profile>=1 && plan.profile<=3 && plan.repeat>=1 && plan.repeat<=48 &&
      (plan.cycles===200 || plan.cycles>=1 && plan.cycles<=60) && plan.tag>=0 && plan.tag<=2, '采集参数超出范围')
    q.set([plan.profile,plan.cycles,plan.repeat,plan.tag],8);put(q,16,Math.floor(Date.now()/1000))
  }
  return q
}
export function parseJob(p:Uint8Array) {
  check(p[3]<jobStates.length,'未知采集状态')
  return {state:p[3],id:u32(p,4),profile:p[8],cycles:p[9],repeat:p[10],tag:p[11],
    segment:p[12],count:p[13],reason:p[14],ready:!!p[15],start:u32(p,16),total:u16(p,20),rejected:u16(p,22),tf:!!p[27]}
}
export type Job=ReturnType<typeof parseJob>
export function parseIndex(a:Uint8Array) {
  const ids=(n:number,offset:number)=>Array.from({length:n},(_,i)=>i).filter(i=>a[offset+(i>>3)]&1<<(i&7))
  return {photos:ids(100,16),games:ids(16,30),epoch:u32(a,8),sizes:LIMIT.map((_,i)=>u32(a,32+i*4))}
}
export type Contents=ReturnType<typeof parseIndex>
export function fileName(t:Type,i=0){
  return ['',
    i?'IMG'+String(i).padStart(3,'0')+'.BIN':'BADGE.BIN','BOOK.TXT','BOOK.ICV',
    'G'+String(i).padStart(2,'0')+'.IGP','NFC.TXT','GASMODEL.BIN','AIR2.CSV','BADGE.CSV'][t]
}
export interface Link {
  name:string
  onReady?(air:Air):void
  exchange(q:Uint8Array):Promise<Uint8Array>
  close():Promise<void>
}
export const delay=(ms:number)=>new Promise<void>(r=>setTimeout(r,ms))
export type Progress=(completed:number,total:number)=>void
export class Controller {
  constructor(readonly link:Link){}
  private chain:Promise<unknown>=Promise.resolve()
  private ordered<T>(fn:()=>Promise<T>){
    const run=this.chain.then(fn,fn);this.chain=run.catch(()=>{});return run
  }
  private async checkFrame(q:Uint8Array){
    let a:Uint8Array
    // A timed-out command can already have taken effect. Replay only
    // byte-identical chunks or stateless reads in a fresh session.
    for(let attempt=0;;attempt++){
      try {a=await this.link.exchange(q);break}
      catch(e){
        if(attempt>=2||!(e instanceof ShortUsbFrame)||!canReplay(q))throw e
        await delay(180)
      }
    }
    check(a.length===192 && a[0]===q[0] && a[2]===q[1],'设备应答与请求不符')
    if(q[0]===68)check(a[3]===1,'管理协议版本不匹配')
    if(q[0]===74)check(str(a.subarray(176,184))==='INKJOB01'&&a[184]===17,'采集协议版本不匹配')
    if(a[1])throw new DeviceError(a[1],q[0]===74?jobReasons[a[1]]:undefined)
    return a
  }
  send(q:Uint8Array){return this.ordered(()=>this.checkFrame(q))}
  async air(){return parseSnapshot(await this.send(packet(0)))}
  async list(){return parseIndex(await this.send(packet(3)))}
  async action(n:number,i=0){await this.send(packet(1,n,i))}
  async consent(kind:number,values:number[]=[]){
    const q=kind<=4?packet(2,kind,kind<=2?values[0]:0):packet(11,kind-4)
    if(kind===3||kind===4)values.forEach((v,i)=>put(q,4*(i+1),v))
    if(kind>4)q.set(encoder.encode('CONFIRM'),16)
    await this.send(q)
  }
  async job(op=0,id=0,plan?:Plan){
    const a=await this.send(jobPacket(op,id,plan))
    check(!id||u32(a,4)===id,'任务号不一致，请先刷新状态')
    return parseJob(a)
  }
  transfer(t:Type,i:number,src:Uint8Array|'remove'|null,progress:Progress,signal?:AbortSignal,overwrite=false){
    return this.ordered(async()=>{
      const upload=src instanceof Uint8Array
      check(Number.isInteger(i) && i>=0 && i<(t===1?100:t===4?16:1),'文件槽位无效')
      check(!src||t<7 && (src!=='remove'||t!==6),'不能删除模型或修改气体记录')
      const q=packet(upload?4:7,t,i)
      if(upload){
        check(src.length>0 && src.length<=LIMIT[t],'文件大小超出限制')
        q[4]=+overwrite;put(q,8,src.length);put(q,12,crc32(src))
      }
      signal?.throwIfAborted()
      const a=await this.checkFrame(q)
      let release=true
      try {
        const size=u32(a,8),crc=u32(a,12)
        check(size>0 && size<=LIMIT[t] && (!upload||size===src.length && crc===u32(q,12)),'传输清单校验失败')
        const b=packet(upload?5:8,t,i);put(b,8,size);put(b,12,crc)
        if(src==='remove'){
          b[1]=9;b.set(encoder.encode('REMOVE'),16)
          await this.checkFrame(b);release=false;return new Uint8Array()
        }
        const out=upload?src:new Uint8Array(size)
        progress(0,size)
        for(let pos=0;pos<size;pos+=CHUNK){
          signal?.throwIfAborted()
          put(b,4,pos)
          const end=Math.min(size,pos+CHUNK)
          if(upload){b.fill(0,16);b.set(out.subarray(pos,end),16)}
          const reply=await this.checkFrame(b)
          check(u32(reply,4)===(upload?end:pos)&&u32(reply,8)===size&&u32(reply,12)===crc,'设备文件偏移不一致')
          if(!upload)out.set(reply.subarray(16,16+end-pos),pos)
          progress(end,size)
        }
        check(crc32(out)===crc,'文件内容校验失败')
        signal?.throwIfAborted()
        if(upload){
          b[1]=6;b.fill(0,16);await this.checkFrame(b);release=false
        }
        return out
      } finally {
        if(release)await this.checkFrame(packet(10)).catch(()=>{})
      }
    })
  }
}
