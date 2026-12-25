import { rememberHost } from './hosts'
import { Link, check,hex,unhex,u32,Push } from './protocol'
import type { Config,ProgressUpdate } from './link'
declare global {
 interface Window {
   mygo?:{call(method:string,...args:unknown[]): Promise<any>}
   verifyClient?:()=>Promise<void>
 }
}
export const native=()=>typeof window!=='undefined' && !!window.mygo?.call
export function invoke(method:string,...args:unknown[]){
  if(!window.mygo)throw new Error('此操作需要 Windows 版 InkCard')
  return window.mygo.call('Bridge.'+method,...args)
}
export async function appJSON<T>(m:string,...args:unknown[]):Promise<T>{
  return JSON.parse(await invoke(m,...args))
}
export type HostInfo={method:Config['method'],target:string,slot:number}
export type BoardPort={Name:string,Known:boolean}
export type Package={Version:number,Bytes:number,SHA256:string,Target:string,File:string}
let nextFileTicket=0
const pushFile:Push=async(header,data,progress)=>{
  const ticket=nextFileTicket=nextFileTicket%0x7fffffff+1
  const pos=u32(header,4),size=u32(header,8)
  const parts:string[]=[]
  for(let i=0;i<data.length;i+=8192)parts.push(String.fromCharCode(...data.subarray(i,i+8192)))
  let active=true,polling=false
  const timer=setInterval(async()=>{
    if(polling)return
    polling=true
    try{
      const n=await invoke('FileProgress',ticket)
      if(active&&Number.isInteger(n)&&n>pos&&n<pos+data.length)progress(n,size)
    }catch{/* The signed window receipt remains mandatory. */}
    finally{polling=false}
  },350)
  try{
    const done=await invoke('FileWindow',ticket,hex(header.subarray(0,20)),btoa(parts.join('')))
    check(done===true,'未收到分块回执')
  }finally{active=false;clearInterval(timer)}
}
export const nativeLink=(info:HostInfo):Link=>({
  wired:info.method==='serial',
  name:(info.method==='serial'?info.target:info.method==='wifi'?'Wi-Fi':'蓝牙')+' · '+(info.slot===4?'原配对':'槽位 '+(info.slot+1)),
  push:info.method==='bluetooth'||info.method==='wifi'?pushFile:undefined,
  onReady(air){rememberHost(info,air)},
  async exchange(q){check(q.length===192,'管理帧长度错误');return unhex(await invoke('Frame',hex(q)))},
  async close(){await invoke('Disconnect')}
})
export async function connectNative(conf:Config,show:ProgressUpdate){
  let pending=true
  const timer=setInterval(async()=>{
    try{const code=await invoke('Pairing');if(pending&&code)show(code)}catch{/* main request handles aborts */}
  },500)
  try{
    const info=await appJSON<HostInfo>('Connect',JSON.stringify(conf))
    return nativeLink(info)
  }finally{pending=false;clearInterval(timer);show('')}
}
export async function save(name:string,bytes:Uint8Array,mime='application/octet-stream'){
  if(native()){
    const strings:string[]=[]
    for(let i=0;i<bytes.length;i+=8192)strings.push(String.fromCharCode(...bytes.subarray(i,i+8192)))
    if(!await invoke('Save',name,btoa(strings.join(''))))throw new Error('已取消保存')
    return
  }
  const url=URL.createObjectURL(new Blob([bytes],{type:mime}))
  const a=document.createElement('a')
  a.href=url;a.download=name;a.click()
  setTimeout(()=>URL.revokeObjectURL(url),60000)
}
