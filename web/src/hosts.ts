import type { HostInfo } from './desktop'
import type { Air } from './protocol'

const retiredAddress='192.168.58.1'
type Cache=Pick<Storage,'getItem'|'setItem'>
type History={last:Pick<HostInfo,'method'|'slot'>|null,lan:string}

// Match the Windows dialer's private IPv4 policy. A hotspot address must
// never become the default on the user's next visit to their home network.
function routerIP(value:unknown):string {
  if(typeof value!=='string'||value.length>15||value===retiredAddress)return ''
  const parts=value.split('.')
  if(parts.length!==4||parts.some(s=>!/^(0|[1-9]\d{0,2})$/.test(s)||Number(s)>255))return ''
  const [a,b]=parts.map(Number)
  return a===10||a===172&&b>=16&&b<=31||a===192&&b===168?value:''
}

export function loadHost(cache?:Cache):History {
  let lan=''
  try{
    const store=cache??localStorage
    lan=routerIP(store.getItem('ink.lan'))
    const old=JSON.parse(store.getItem('ink.last')||'null')
    if(old&&['serial','bluetooth','wifi'].includes(old.method)&&Number.isInteger(old.slot)&&old.slot>=0&&old.slot<=4){
      // Older versions stored the target together with the transport.
      if(!lan&&old.method==='wifi')lan=routerIP(old.target)
      return {last:{method:old.method,slot:old.slot},lan}
    }
  }catch{/* Private or corrupt storage must not prevent a connection. */}
  return {last:null,lan}
}

export function rememberHost(info:HostInfo,air:Pick<Air,'ip'|'direct'>,cache?:Cache) {
  try{
    const store=cache??localStorage
    const current=air.direct?'':routerIP(info.method==='wifi'?info.target:air.ip)
    const lan=current||loadHost(store).lan
    if(lan)store.setItem('ink.lan',lan)
    store.setItem('ink.last',JSON.stringify({method:info.method,slot:info.slot}))
  }catch{/* Keep the authenticated connection even if the disk is full. */}
}
