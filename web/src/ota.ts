import {check,u32,hex,crc32,encoder,Progress} from './protocol'
import type {Package} from './desktop'
export type Receipt={Bytes:number,Version:number,Rebooting:boolean,Running:boolean}
export async function inspectOTA(list:File[]){
  const file=list.find(f=>f.name==='ota.json'),app=list.find(f=>f.name==='app_pack.rbl')
  check(list.length===2&&file&&app&&file.size<=8192,'请同时选择 ota.json 和 app_pack.rbl')
  const info=JSON.parse(await file.text())
  check(app.size>96&&app.size<=3400*1024,'文件长度超出 OTA 分区')
  return validateOTA(info,new Uint8Array(await app.arrayBuffer()))
}
async function validateOTA(info:{target:string;file:string;bytes:number;version:number;sha256:string},b:Uint8Array){
  check(info.target==='INK-BK7258-462000-RBL1'&&Number.isInteger(info.version)&&info.version>=0x40000&&info.version<0x50000&&info.file==='app_pack.rbl','需要 InkCard 4.x 显示版升级包')
  check(b.length===info.bytes&&b.length>96&&b.length<=3400*1024,'RBL 长度与清单不一致')
  check(hex(b.slice(0,6))==='52424c000201'&&hex(b.slice(12,16))==='61707000','RBL 格式或分区不符')
  check(u32(b,84)>1280*1024&&u32(b,84)<=4160*1024&&u32(b,88)===b.length-96&&u32(b,92)===crc32(b.subarray(0,92))&&u32(b,76)===crc32(b.subarray(96)),'RBL 校验失败')
  const hash=hex(new Uint8Array(await crypto.subtle.digest('SHA-256',b)))
  check(hash===String(info.sha256).toLowerCase(),'固件 SHA-256 与清单不符')
  return {Version:info.version,Bytes:b.length,SHA256:hash,Target:info.target,File:info.file} as Package
}

type Pipe=Pick<import('./link').BleWire,'write'|'read'|'block'>
type Cipher=Awaited<ReturnType<typeof import('./link').negotiate>>
const why=['','目标设备或版本不符','需要外部供电和匹配的 OTA 分区','请回到空气主页等待空闲',
  '内存不足','传输中断','固件校验失败','确认失败','暂存区回读失败']
export async function bleUpdate(wire:Pipe,begin:()=>Promise<Cipher>,data:Uint8Array,b:Package,install:boolean,progress:Progress):Promise<Receipt>{
  // Recheck the selected bytes, including before the independent install.
  await validateOTA({target:b.Target,file:b.File,version:b.Version,bytes:b.Bytes,sha256:b.SHA256},data)
  const digest=new Uint8Array(await crypto.subtle.digest('SHA-256',data))
  const q=new Uint8Array(192),header=new DataView(q.buffer)
  q.set([85,install?2:1])
  header.setUint32(4,data.length);header.setUint32(8,b.Version)
  q.set(encoder.encode(b.Target),12);q.set(digest,40)
  const c=await begin()
  await wire.write(await c.encrypt(q),false)
  const receive=async (stage:number)=>{
    const iv=new Uint8Array(12);iv.set([82,stage])
    const a=await c.decrypt(await wire.read(48,stage===2?240000:20000),iv)
    check(a.length===32&&hex(a.slice(0,4))==='494b5531'&&a[4]===stage,'固件升级应答不匹配')
    check(a[5]===0,why[a[5]]||'卡片拒绝升级')
    const dv=new DataView(a.buffer,a.byteOffset,a.length)
    check(a[7]&&dv.getUint32(16)===3400*1024&&dv.getUint32(12)===data.length,'分区或长度不匹配')
    const active=dv.getUint32(8)
    check(active>=0x40003&&active<0x50000,'请先安装带蓝牙升级功能的固件')
    if(install&&stage<2)check(a[6]&&b.Version>active,'请接好 USB 并选择更高版本')
    return active
  }
  await receive(0)
  progress(0,data.length)
  let verified=0
  for(let i=0;i<data.length;i+=4096){
    const iv=new Uint8Array(12)
    iv[0]=68;new DataView(iv.buffer).setUint32(8,i)
    const end=Math.min(i+4096,data.length)
    const finished=await wire.block(i/4096,await c.encrypt(data.subarray(i,end),iv))
    if(finished){
      verified=await receive(1)
      check(end===data.length,'升级包提前结束')
    }
    progress(end,data.length)
  }
  check(verified,'未收到整包校验应答')
  if(install){
    const iv=new Uint8Array(12);iv[0]=65
    try{
      await wire.write(await c.encrypt(digest,iv),false)
      await receive(2)
    }catch{throw new Error('安装确认后未收到成功回执。保持供电，核对版本，勿重复提交。')}
  }
  return {Version:verified,Bytes:data.length,Rebooting:install,Running:false}
}
