import {check,u32,hex,crc32} from './protocol'
import type {Package} from './desktop'
export type Receipt={Bytes:number,Version:number,Rebooting:boolean,Running:boolean}
export async function inspectOTA(list:File[]){
  const file=list.find(f=>f.name==='ota.json'),app=list.find(f=>f.name==='app_pack.rbl')
  check(list.length===2&&file&&app&&file.size<=8192,'请同时选择 ota.json 和 app_pack.rbl')
  const info=JSON.parse(await file.text())
  check(info.target==='INK-BK7258-462000-RBL1'&&Number.isInteger(info.version)&&info.version>=0x40000&&info.version<0x50000&&info.file===app.name,'需要 InkCard 4.x 显示版升级包')
  check(app.size===info.bytes&&app.size>96&&app.size<=3400*1024,'RBL 长度与清单不一致')
  const b=new Uint8Array(await app.arrayBuffer())
  check(hex(b.slice(0,6))==='52424c000201'&&hex(b.slice(12,16))==='61707000','RBL 格式或分区不符')
  check(u32(b,84)>1280*1024&&u32(b,84)<=4160*1024&&u32(b,88)===b.length-96&&u32(b,92)===crc32(b.subarray(0,92))&&u32(b,76)===crc32(b.subarray(96)),'RBL 校验失败')
  const hash=hex(new Uint8Array(await crypto.subtle.digest('SHA-256',b)))
  check(hash===String(info.sha256).toLowerCase(),'固件 SHA-256 与清单不符')
  return {Version:info.version,Bytes:b.length,SHA256:hash,Target:info.target,File:app.name} as Package
}
