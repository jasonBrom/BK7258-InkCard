// The firmware interface is little endian. Each request is exactly one
// authenticated 192-byte record. Telemetry has validity bits, never fill
// unavailable sensor outputs with zero.
export const ID = {photo:1, book:2, cover:3, game:4, nfc:5, model:6, air:7, climate:8} as const
export const originals={EPUB:10,MOBI:11,AZW3:12,AZW:13,HTML:14,FB2:15,DOCX:16,MD:17,TXT:18,PDB:19} as const
export type Original=typeof originals[keyof typeof originals]
export type Type = typeof ID[keyof typeof ID] | Original
export const suffixes=Object.keys(originals)
export function originalType(name:string):Original|undefined{
  const ext=name.slice(name.lastIndexOf('.')+1).toUpperCase()
  if(!name.includes('.'))return
  if(ext==='PRC')return originals.MOBI
  if(ext==='HTM'||ext==='XHTML')return originals.HTML
  if(ext==='MARKDOWN')return originals.MD
  return Object.hasOwn(originals,ext)?originals[ext as keyof typeof originals]:undefined
}
export const isOriginal=(t:number):t is Original=>Number.isInteger(t)&&t>=10&&t<10+suffixes.length
export const CHUNK = 176
export const FILE_WINDOW=256*1024, MAX_ORIGINAL=512*1024*1024
// One B5 session per window. Positions are absolute, BLE block numbers
// restart at zero, and a D16 receipt is needed before reusing a book buffer.
export type Push=(header:Uint8Array,data:Uint8Array,progress:Progress)=>Promise<void>
function bulkHeader(q:Uint8Array,pos:number,n:number){
  const h=packet(5,q[2],q[3]);h[0]=66
  h.set(q.subarray(8,16),8)
  return put(put(h,4,pos),16,n)
}
function bulkReady(r:Uint8Array){return str(r.subarray(16,20))==='B4K1'}
export const LIMIT = [0,192016,2*1024*1024,19420,256,48,2141,4*1024*1024,4*1024*1024,0,...suffixes.map(()=>4*1024*1024)]
export const labels = ['空气质量','我的相框','小智助手','电子书','气体识别','设备信息','游戏','控制中心']
export const pageFor = (page:number,view:number) =>
  ({1:'空气趋势',7:'连接设备',10:'设备信息',20:'显示设置',21:'按键设置',25:'海拔计',34:'小智设置',36:'Home Assistant',37:'连接设备',38:'等待确认',39:'忘记配对',40:'书架',42:'电脑副屏',46:'电池与续航',48:'深度清屏'} as Record<number,string>)[view]||labels[page]||'未知页面'
export const errors = [
  '', '设备正忙，请退出当前操作并回到空气主页', '参数与固件不匹配', '没有检测到 TF 卡',
  '指定文件不存在', '内容、长度或 CRC 校验未通过', 'TF 卡读写失败，请检查卡片连接和文件系统',
  '卡片内容已变，请刷新后重试', '供电不足，请接入 USB 并重试',
  '需要在卡片上确认，或先把小智切换到按键模式', '卡片暂存空间不足', '参数超出范围',
  '设备操作超时，请先核对结果', '配对已满，请在卡片「连接设备」中忘记所有配对设备',
  '当前版本不支持此操作', '文件已经存在，或其他客户端正在传输',
]
export class ShortUsbFrame extends Error {}
export function canReplay(q:Uint8Array){
  return q[0]===68&&([0,3,5,8,12,17,18,20].includes(q[1])||(q[1]===19&&q[2]===0&&q[3]===1))||q[0]===74&&(q[1]===0||q[1]===3)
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
export function crc32(q:Uint8Array,previous=0){
  let x=previous^0xffffffff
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
  const packed=!!(a[135]&1)&&a[133]<4&&a[134]<5
  const fg=(a[135]>>2)&3,bg=(a[135]>>4)&3
  // Mode 3 is the completed one-shot display, never a preference.
  // Older firmware and reserved/malformed flags stay conservative.
  const gc16=n(4)>=0x4001a&&!!(a[135]&128)&&(
    (fg===3&&bg<3&&a[64]===1&&a[65]===2)||
    (bg===3&&fg<3&&a[64]===3&&!!(a[135]&64)))
  const canGray=packed&&!!(a[135]&2)&&((fg<3&&bg<3)||gc16)
  const flags=n(16),valid=(bit:number)=>!!(flags & (1<<bit)) && n(12)<20000
  const v=(bit:number,x:number,divisor=1)=>valid(bit)?s(x)/divisor:null
  check(n(4)>>>16===4 && a[64]<8, '需要山岚 4.x 显示固件')
  return {
    firmware:version(n(4)),canRidge:n(4)>=0x40104,panelSettings:n(4)>=0x40100,seq:n(8),age:n(12),flags,usb:!!(n(20)&1),charging:(n(20)&3)===3,
    mv:n(24),temperature:v(0,28,100),humidity:v(0,32,100),pressure:v(0,36,100),
    gas:v(1,40,1000),iaq:v(2,44,10),tvoc:v(3,48),eco2:v(4,52),height:flags&16384?v(5,140,10):v(5,56),
    uptime:n(60),page:a[64],view:a[65],focus:a[66],accuracy:a[67],beacon:!!a[68],voice:a[69],
    homeWifi:!!(flags&(1<<27)),homeReady:!!(flags&(1<<28)),homeEnabled:!!(flags&(1<<29)),
    inkBeacon:!!(flags&(1<<17)),extended:!!a[68]&&!!(flags&(1<<18)),
    pace:(flags>>>23)&7,reserve:!!(flags&(1<<26)),
    powerMode:(flags>>>19)&3,quiet:!!(flags&(1<<21)),paperIdle:!!(flags&(1<<22)),
    reference:a[70],owners:a[71],qnh:n(72),photo:a[76],photos:a[77],airOnly:!!a[78],
    confirm:a[79],ownerScreen:a[181],ip:str(a.subarray(80,96)),trim:[96,100,104,108].map(s),
    bookCount:a[182],bookChoice:a[183],chapters:n(184),bookCRC:n(188),
    bookPage:n(112),bookPages:n(116),builtin:n(120),epoch:n(124),localHeight:s(128)/10,
    frameStyle:a[133],frameTone:a[134],canPrint:packed,
    canGray,can16:canGray&&n(4)>=0x4001a,fast16:canGray&&n(4)>=0x4001b,frameGray:canGray?fg:0,bookGray:canGray?bg:0,
    grayCover:canGray&&a[64]===3&&!!(a[135]&64),grayShown:canGray&&!!(a[135]&128),
    model:{state:a[132],id:n(136),label:str(a.subarray(144,176)),complete:a[176],votes:a[177],best:a[178],classes:a[179],error:a[180]},
    paused:!!(flags&64),running:!!(flags&128),online:!!(flags&256),direct:!!(flags&8192),checkHeight:!!(flags&512),
    at:Date.now(),
  }
}
export type Air=ReturnType<typeof parseSnapshot>
export const panelFields=[
  ['刷新方式',['局部刷新','全局刷新']],
  ['静置清屏',['关闭','5 分钟','15 分钟','30 分钟','60 分钟','120 分钟']],
  ['默认图片',['柔和黑白','纯黑白','纯四灰','平滑四灰']],
  ['拨轮方向',['正常','反向']],
  ['长按时长',['0.8 秒','0.6 秒','1.1 秒']],
  ['相框样式',['满屏','留白','题签','负片']],
  ['相框算法',['跟随系统','按文件','柔和黑白','有序网点','柔和颗粒','纯黑白','纯四灰','平滑四灰']],
] as const
function validField(i:number,n:number){
  return Number.isInteger(i)&&i>=0&&i<panelFields.length&&Number.isInteger(n)&&n>=0&&n<panelFields[i][1].length
}
export function parsePanel(a:Uint8Array){
  check(a.length===192&&a[4]===1,'显示设置版本不匹配')
  const values=Array.from(a.subarray(5,5+panelFields.length))
  check(values.every((v,i)=>validField(i,v)),'卡片返回了未知的显示或按键选项')
  return values
}
export function panelRequest(i:number,n:number,previous:number){
  check(validField(i,n)&&validField(i,previous)&&n!==previous,'请重新读取卡片设置')
  const q=packet(2,5,i)
  q[4]=n;q[5]=previous;q.set(encoder.encode('ICP1'),8)
  return q
}
// A later D0 may belong to a different still even if it also reports 16 grays.
function sameSubject(seen:Air,now:Air){
  return now.can16&&now.usb&&now.firmware===seen.firmware&&now.page===seen.page&&
    now.epoch===seen.epoch&&now.uptime>=seen.uptime&&
    (now.page===1?(now.view===seen.view||now.view===2)&&now.photo===seen.photo&&
      now.photo<now.photos&&now.frameStyle===seen.frameStyle&&now.frameTone===seen.frameTone:
      now.grayCover&&now.view===seen.view&&now.bookChoice===seen.bookChoice&&now.bookCRC===seen.bookCRC)
}
export function trialReady(a:Air){
  return a.can16&&a.usb&&a.frameGray!==3&&a.bookGray!==3&&(
    (a.grayCover&&[0,45].includes(a.view))||(a.page===1&&[0,2,41].includes(a.view)&&a.photo>=2&&a.photo<a.photos))
}
export function parseIdle(a:Uint8Array){
  check(a.length===192&&a[4]===1&&a[5]<3&&a[6]<2&&a[7]<2&&a[44]<5&&a[45]<2,'卡片未返回有效的休眠统计')
  const seconds=(u32(a,28)+u32(a,32)*4294967296)/1000
  check(Number.isSafeInteger(Math.round(seconds*1000)),'休眠时长超出范围')
  const decodePeriod=()=>{
    if(a[46]!==1||!a[47])return undefined
    check(a[47]<=2,'无法识别电池统计区间')
    const times=Array.from({length:10},(_,i)=>u32(a,48+8*i)+u32(a,52+8*i)*4294967296)
    const levels=times.slice(0,7),total=levels.reduce((x,y)=>x+y,0)
    check(Number.isSafeInteger(total)&&times.slice(7).every(n=>n<=total),'电池统计超过了记录时长')
    return {ongoing:a[47]===1,total,levels,requested:times[7],drive:times[8],permitted:times[9],activations:u32(a,128)}
  }
  // WAK1 is cumulative. A short unplug can register keys even when
  // there's no completed battery period. Never bind it to a single period.
  const wake=decoder.decode(a.subarray(132,136))==='WAK1'?{
    keyIrqs:u32(a,136),actions:u32(a,140),levelEdges:u32(a,144),usbIrqs:u32(a,148),
    samples:u32(a,152),warnings:u32(a,156),maxLate:u32(a,160),
    batterySamples:u32(a,164),batteryWarnings:u32(a,168),batteryMaxLate:u32(a,172),
    batteryActions:u32(a,176)
  }:undefined
  return {wake,votes:u32(a,8),skipped:u32(a,12),alarms:u32(a,16),longest:u32(a,24),seconds,
    hasPeriodStats:a[46]===1,period:decodePeriod()}
}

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
  return {photos:ids(100,16),games:ids(16,30),epoch:u32(a,8),sizes:LIMIT.slice(0,9).map((_,i)=>u32(a,32+i*4)),
    originals:a[68]===1,slots:suffixes.map((_,i)=>ids(8,69+i)),books:a[79],cut:!!a[80],
    catalog:a[81]===1,jackets:a[81]===1&&a[82]===1,packedJackets:a[83]===1,revision:u32(a,84)}
}
export type Contents=ReturnType<typeof parseIndex>
export type BookEntry={index:number,type:Original|2,slot:number,title:string,clipped:boolean,size:number}
function withCatalog(q:Uint8Array,list:Contents){
  check(list.catalog&&list.books<=128,'此固件暂不支持书架列表')
  return put(put(q,4,list.epoch),8,list.revision)
}
export function parseBooks(a:Uint8Array,list:Contents,start:number):BookEntry[]{
  check(a.length===192&&u32(a,8)===list.revision&&a[4]===list.books&&a[5]===start&&
        a[6]===Math.min(3,list.books-start),'书架内容已变化，请刷新')
  return Array.from({length:a[6]},(_,i)=>{
    const p=12+i*60,type=a[p],slot=a[p+1],len=a[p+2]
    check((type===2&&slot===0||isOriginal(type)&&(slot<8||slot===255))&&len<=52,'书籍目录校验失败')
    const title=new TextDecoder('utf-8',{fatal:true}).decode(a.slice(p+8,p+8+len))
    return {index:start+i,type:type as Original|2,slot,title,clipped:!!a[p+3],size:u32(a,p+4)}
  })
}
// The size comes only from a checked ICJ2 header. Decode runs before
// undoing the row predictor (including any low padding bits).
function unpackJacket(b:Uint8Array,stride:number,size:number){
  const pixels=new Uint8Array(size)
  let p=0
  for(let i=0;i<b.length;){
    const code=b[i++],n=code<128?code+1:257-code
    check(code!==128&&n<=size-p&&i+(code<128?n:1)<=b.length,'封面压缩数据超出范围')
    if(code<128){pixels.set(b.subarray(i,i+n),p);i+=n}
    else pixels.fill(b[i++],p,p+n)
    p+=n
  }
  check(p===size,'封面压缩数据不完整')
  for(let i=stride;i<size;i++)pixels[i]^=pixels[i-stride]
  return pixels
}
export type Jacket=ReturnType<typeof parseJacket>
export function parseJacket(b:Uint8Array,list:Contents,entry:BookEntry){
  check(b.length>=28&&b.length<=LIMIT[3],'封面数据无效')
  const packed=list.packedJackets&&u32(b,0)===0x324a4349
  check(packed||u32(b,0)===0x314a4349,'封面格式不支持')
  check(u32(b,4)===list.epoch&&u32(b,8)===list.revision&&u32(b,12)===entry.index&&
    u32(b,16)===entry.size,'书架内容已变化，请刷新')
  const w=u16(b,20),h=u16(b,22),nt=b[24],na=b[25],offset=28+nt+na
  const stride=Math.ceil(w/8),size=stride*h
  check(nt>0&&nt<=120&&na<=72&&!u16(b,26)&&w<=384&&h<=400&&!!w===!!h&&
    (packed?offset<b.length&&b.length<offset+size:offset+size===b.length),'封面尺寸或文字长度有误')
  const payload=b.subarray(offset)
  const pixels=packed?unpackJacket(payload,stride,size):payload
  const text=new TextDecoder('utf-8',{fatal:true})
  return {title:text.decode(b.subarray(28,28+nt)),author:text.decode(b.subarray(28+nt,offset)),
    art:w?{w,h,pixels}:undefined}
}
export function fileName(t:Type,i=0){
  if(isOriginal(t))return 'ICB'+String(i).padStart(2,'0')+'.'+suffixes[t-10]
  return ['',
    i?'IMG'+String(i).padStart(3,'0')+'.BIN':'BADGE.BIN','BOOK.TXT','BOOK.ICV',
    'G'+String(i).padStart(2,'0')+'.IGP','NFC.TXT','GASMODEL.BIN','AIR2.CSV','BADGE.CSV'][t]
}
export interface Link {
  name:string
  wired?:boolean
  push?:Push
  update?(image:Uint8Array,pkg:import('./desktop').Package,install:boolean,progress:Progress):Promise<import('./ota').Receipt>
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
        await delay(attempt?1800:350)
      }
    }
    check(a.length===192 && a[0]===q[0] && a[2]===q[1],'设备应答与请求不符')
    if(q[0]===68)check(a[3]===1,'管理协议版本不匹配')
    if(q[0]===74)check(str(a.subarray(176,184))==='INKJOB01'&&a[184]===17,'采集协议版本不匹配')
    // D3 retains error 6 for older clients. Only its reserved TF extension
    // distinguishes an initialization timeout from a later filesystem error.
    if(q[0]===68 && q[1]===3 && a[1]===6 && a[88]===84 && a[89]===70 && a[90]===1)
      throw new DeviceError(6,'卡槽已检测到 TF 卡，但卡片没有响应。请将设备完全断电后重新插卡，再读取目录。')
    if(a[1])throw new DeviceError(a[1],q[0]===74?jobReasons[a[1]]:undefined)
    return a
  }
  send(q:Uint8Array){return this.ordered(()=>this.checkFrame(q))}
  update(image:Uint8Array,pkg:import('./desktop').Package,install:boolean,progress:Progress){
    return this.ordered(async()=>{
      const update=this.link.update
      check(update,'需要蓝牙管理连接')
      const a=await this.checkFrame(packet(0))
      check(u32(a,4)>=0x40003 && (u32(a,4)>>>16)===4,'需要 4.0.3 或更高版本的显示固件')
      check(!a[64]&&!a[65]&&!(a[16]&192)&&!!(a[20]&1),'请接好 USB 电源，回到空气主页，等采集结束')
      return update(image,pkg,install,progress)
    })
  }
  async air(){return parseSnapshot(await this.send(packet(0)))}
  async list(){return parseIndex(await this.send(packet(3)))}
  async shelf(list:Contents,start:number){
    check(Number.isInteger(start)&&start>=0&&start<=list.books,'书架页码超出范围')
    return parseBooks(await this.send(withCatalog(packet(12,start),list)),list,start)
  }
  async openBook(list:Contents,index:number){
    check(Number.isInteger(index)&&index>=0&&index<list.books,'所选书籍已变化')
    await this.send(withCatalog(packet(1,20,index),list))
  }
  async showJacket(list:Contents,index:number){
    check(list.jackets&&Number.isInteger(index)&&index>=0&&index<list.books,'书架已变化或固件不支持封面')
    await this.send(withCatalog(packet(1,22,index),list))
  }
  async jacket(list:Contents,entry:BookEntry,progress:Progress,signal?:AbortSignal){
    check(list.jackets&&Number.isInteger(entry.index)&&entry.index>=0&&entry.index<list.books,'书架已变化或固件不支持封面')
    // Type 20 is an in-memory snapshot. It is never a path or a writable slot.
    const q=withCatalog(packet(13,20,entry.index),list)
    if(list.packedJackets)put(q,12,1)
    const bytes=await this.exchangeFile(q,LIMIT[3],null,progress,signal)
    return parseJacket(bytes,list,entry)
  }
  async action(n:number,i=0){await this.send(packet(1,n,i))}
  preview16(seen:Air,wait=delay){
    // Keep consent, the one write and readback together. Never replay D1.
    return this.ordered(async()=>{
      const read=async()=>parseSnapshot(await this.checkFrame(packet(0)))
      const now=await read()
      check(trialReady(seen)&&trialReady(now)&&sameSubject(seen,now)&&now.view===seen.view,
        '卡片的画面或供电已变化，请重新确认')
      const started=performance.now()
      await this.checkFrame(packet(1,23,0x23))
      // 4.0.27 uses one power cycle. A full-bleed photo can still take
      // longer than a cover. If the first D0 is early, read D0 once more.
      const times=now.fast16?[now.page===1?3300:2800,6600]:[6600]
      for(const ms of times){
        await wait(Math.max(0,ms-(performance.now()-started)))
        const last=await read()
        check(sameSubject(now,last),'供电或画面已变，无法核对本次结果。请勿连续重试。')
        if(last.grayShown&&(last.page===1?last.frameGray:last.bookGray)===3)return last
      }
      throw Error('未确认 16 灰显示。请检查原图是否保留灰阶，勿连续重试。')
    })
  }
  async panel(){return parsePanel(await this.send(packet(20)))}
  async idleStats(){return parseIdle(await this.send(packet(17)))}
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
  uploadOriginal(type:Original,slot:number,book:Blob,progress:Progress,signal?:AbortSignal){
    return this.ordered(async()=>{
      const push=this.link.push,size=book.size
      check(push&&isOriginal(type)&&Number.isInteger(slot)&&slot>=0&&slot<8,'当前连接无法分块写入原书')
      check(size>0&&size<=MAX_ORIGINAL,'原书为空或超过 512 MiB')
      const read=async(p:number)=>{
        signal?.throwIfAborted()
        const data=new Uint8Array(await book.slice(p,p+FILE_WINDOW).arrayBuffer())
        check(data.length===Math.min(size-p,FILE_WINDOW),'原书发生变化，请重新选择')
        signal?.throwIfAborted()
        return data
      }
      let crc=0
      for(let i=0;i<size;i+=FILE_WINDOW)crc=crc32(await read(i),crc)
      const q=packet(4,type,slot);q[5]=1;put(q,8,size);put(q,12,crc)
      const r=await this.checkFrame(q)
      let committed=false
      try{
        check(bulkReady(r)&&r[20]===1&&u32(r,4)===0&&u32(r,8)===size&&u32(r,12)===crc,'卡片未确认分块写入，请核对固件和文件')
        let sum=0
        progress(0,size)
        for(let at=0;at<size;at+=FILE_WINDOW){
          const data=await read(at),end=at+data.length
          sum=crc32(data,sum)
          await push(bulkHeader(q,at,data.length),data,progress)
          signal?.throwIfAborted()
          q[1]=16;put(q,4,end)
          const reply=await this.checkFrame(q)
          check(u32(reply,4)===end&&u32(reply,8)===size&&u32(reply,12)===crc,'卡片回读的文件位置不符')
          progress(end,size)
        }
        check(sum===crc,'原书已变化，已取消写入')
        signal?.throwIfAborted()
        q[1]=6;await this.checkFrame(q);committed=true
      }finally{if(!committed)await this.checkFrame(packet(10)).catch(()=>{})}
    })
  }
  async transfer(t:Type,i:number,src:Uint8Array|'remove'|null,progress:Progress,signal?:AbortSignal,overwrite=false){
    const upload=src instanceof Uint8Array
    check(Number.isInteger(i) && i>=0 && i<(t===1?100:t===4?16:isOriginal(t)?8:1),'无效的文件编号')
    check(!(isOriginal(t)&&overwrite),'原版书只可写入空位')
    check(!src||(t<7||isOriginal(t)) && (src!=='remove'||t!==6),'不能删除模型或修改气体记录')
    const q=packet(upload?4:7,t,i)
    if(upload){
      check(src.length>0 && src.length<=LIMIT[t],'文件大小超出限制')
      q[4]=+overwrite;put(q,8,src.length);put(q,12,crc32(src))
    }
    return this.exchangeFile(q,LIMIT[t],src,progress,signal)
  }
  private exchangeFile(q:Uint8Array,limit:number,src:Uint8Array|'remove'|null,progress:Progress,signal?:AbortSignal){
    return this.ordered(async()=>{
      const upload=src instanceof Uint8Array
      signal?.throwIfAborted()
      const a=await this.checkFrame(q)
      let release=true
      try {
        const size=u32(a,8),crc=u32(a,12)
        check(size>0 && size<=limit && (!upload||size===src.length && crc===u32(q,12)),'传输清单校验失败')
        const b=packet(upload?5:8,q[2],q[3]);put(b,8,size);put(b,12,crc)
        if(src==='remove'){
          b[1]=9;b.set(encoder.encode('REMOVE'),16)
          await this.checkFrame(b);release=false;return new Uint8Array()
        }
        const out=upload?src:new Uint8Array(size)
        progress(0,size)
        if(upload&&this.link.push&&bulkReady(a)&&size>=4096){
          for(let pos=0;pos<size;pos+=FILE_WINDOW){
            signal?.throwIfAborted()
            const data=src.subarray(pos,pos+FILE_WINDOW)
            await this.link.push(bulkHeader(q,pos,data.length),data,progress)
            progress(pos+data.length,size)
          }
        }else for(let pos=0;pos<size;pos+=CHUNK){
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
