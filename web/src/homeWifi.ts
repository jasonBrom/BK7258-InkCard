import {check,Controller,encoder,hex,packet,u32,unhex} from './protocol'

export const homeStates=['等待首份读数','正在连接路由器','正在发送','已收到回执','连接路由器超时',
  '请检查网络与端口','请检查集成、地址与配对码','没有收到有效回执','发送组件不可用','上报暂停']

export function homeAddress(input:string){
  const m=/^(?:http:\/\/)?((?:\d{1,3}\.){3}\d{1,3})(?::(\d{1,5}))?\/?$/i.exec(input.trim())
  check(m,'请填局域网 IPv4 地址和端口，例如 http://192.168.1.20:8123')
  const octets=m[1].split('.')
  const ip=octets.map(Number),port=Number(m[2]??8123)
  check(octets.every((s,i)=>s===String(ip[i])&&ip[i]<=255)&&ip[3]>0&&ip[3]<255&&
    (ip[0]===10||ip[0]===192&&ip[1]===168||ip[0]===172&&ip[1]>=16&&ip[1]<=31),
    '只支持局域网私有 IPv4 地址，末段需在 1 到 254 之间')
  check(port>0&&port<65536,'请核对服务端口')
  return {ip,port,address:m[1]+':'+port}
}

export function homeStatus(data:Uint8Array){
  check(data.length===192 && data[0]===68 && !data[1] && data[2]===19 && data[3]===1 &&
    data[4]<=1 && data[5]<=data[4] && data[6]<homeStates.length && data[7]<=5,'请核对卡片版本和连接')
  const ready=!!data[4],enabled=!!data[5],delivered=u32(data,28)
  const address=ready?homeAddress(Array.from(data.slice(8,12)).join('.')+':'+(data[12]+256*data[13])).address:''
  const route=ready?hex(data.subarray(16,24)):''
  return {ready,enabled,address,route,suffix:route.slice(-6).toUpperCase(),state:homeStates[data[6]],
    attempts:u32(data,24),delivered,failures:data[7],last:delivered?u32(data,40):null,
    demand:u32(data,36),next:enabled?u32(data,44):null}
}

// The key goes only into one authenticated serial command. Never put it
// in a URL, error text, persisted preferences, or a retryable read.
export async function homeCommand(dev:Controller,action:'read'|'pair'|'clear',host='',code=''){
  check(dev.link.wired,'请通过 USB 连接卡片')
  const kind=action==='read'?0:action==='pair'?1:2
  const q=packet(19,kind,1)
  let address='',route=''
  if(kind)q.set(encoder.encode('ICW1'),44)
  try{
    if(action==='pair'){
      const dest=homeAddress(host)
      address=dest.address
      const text=code.trim()
      check(/^[a-f0-9]{64}$/i.test(text)&&!/^([a-f0-9]{2})\1{31}$/i.test(text),
        '请粘贴 InkCard 集成显示的 64 位配对码')
      check(globalThis.crypto?.subtle,'需要支持安全连接的客户端或浏览器')
      q.set(dest.ip,4)
      q[8]=dest.port&255;q[9]=dest.port>>8
      q.set(unhex(text),12)
      route=hex(new Uint8Array(await crypto.subtle.digest('SHA-256',q.slice(12,44)))).slice(0,16)
    }
    const status=homeStatus(await dev.send(q))
    if(action==='pair')check(status.ready&&!status.enabled&&status.address===address&&status.route===route,
      '地址或配对标识没有通过回读，请先读取卡片状态')
    if(action==='clear')check(!status.ready&&!status.enabled,'请重新读取配对状态')
    return status
  }finally{q.fill(0)}
}
