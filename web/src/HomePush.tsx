import {useEffect,useRef,useState} from 'react'
import {RefreshCw,Usb} from 'lucide-react'
import {packet,encoder} from './protocol'
import {Box,InfoLink,Row} from './ui'
import {useCard} from './session'
import {homeCommand,homeStatus} from './homeWifi'

export function HomePush({locked}:{locked:boolean}){
  const {a,dev,busy,run,confirm,previewing}=useCard()
  const [host,address]=useState('')
  const [last,setLast]=useState<{dev:typeof dev,up:number,status:ReturnType<typeof homeStatus>}>()
  const secret=useRef<HTMLInputElement>(null)
  const status=last?.dev===dev&&last.up<=a.uptime&&last.status.ready===a.homeReady&&last.status.enabled===a.homeEnabled?
    last.status:undefined
  const accessible=!!(a.homeWifi&&dev.link.wired&&a.usb&&!previewing)
  useEffect(()=>{
    if(secret.current)secret.current.value=''
    setLast(undefined)
    address('')
  },[dev])
  const standby=!!busy||a.confirm===1||a.running
  const send=(action:'read'|'pair'|'clear')=>run(
    action==='read'?'读取上报状态':action==='pair'?'保存并核对配对信息':'移除 Wi-Fi 上报配对',async()=>{
      const value=secret.current
      const code=action==='pair'?value?.value??'':''
      if(value&&action!=='read')value.value=''
      const info=await homeCommand(dev,action,host,code)
      setLast({dev,up:a.uptime,status:info})
      if(action==='read')return
      address('')
      return action==='clear'?'已停止上报并移除配对，路由器设置保留':'已核对配对信息。请在卡片「设置 → Home Assistant」开启 Wi-Fi 上报。'
    })
  function pair(){
    if(a.homeReady)confirm('替换上报配对','旧配对将失效。保存后，需要在卡片上重新开启 Wi-Fi 上报。',()=>send('pair'),'替换配对',true)
    else void send('pair')
  }
  const [demo,setDemo]=useState(false)
  function toggle(){
    if(previewing){setDemo(!demo);return}
    void run('等待卡片确认',async()=>{
      const q=packet(2,6,a.homeEnabled?0:1)
      q[4]=a.homeEnabled?1:0
      q.set(encoder.encode('IHW1'),8)
      await dev.send(q)
      return '请在卡片上核对 Wi-Fi 上报并短按中键'
    })
  }
  return <Box heading="Home Assistant" kicker="WI-FI">
    <label className="switchLine"><span>Wi-Fi 上报</span>
      <input type="checkbox" className="toggle" checked={previewing?demo:!!a.homeEnabled}
        disabled={locked||!previewing&&(!a.panelSettings||!a.homeReady)} onChange={toggle}/>
    </label>
    <details><summary>上报配对与状态</summary>
    {!previewing&&<p>{!a.homeWifi?'需要 4.0.31 或更新固件':a.homeEnabled?'Wi-Fi 上报已开启':
      a.homeReady?'已配对，等待在卡片上开启':'尚未配对'}</p>}
    {accessible?<div className="homeForm">
      {status?.ready&&<section className="batteryPeriod" aria-label="上报状态">
        <header>InkCard Wi-Fi {status.suffix}<strong>{status.address}</strong></header>
        <Row name="最近一次">{status.enabled?status.state:'已关闭'}</Row>
        <Row name="收到回执 / 尝试">{status.delivered} / {status.attempts}</Row>
        {status.last!==null&&<Row name="上次成功">{Math.floor(status.last/1000)} 秒前</Row>}
        {status.enabled&&status.next!==null&&status.next>0&&<Row name="下次尝试最早还需">{Math.ceil(status.next/1000)} 秒</Row>}
        <p>统计截至上次读取。重启或切换开关后重新计数。</p>
      </section>}
      <label>Home Assistant 局域网地址
        <input className="input" type="text" inputMode="url" autoComplete="off" spellCheck={false}
          placeholder="http://192.168.1.20:8123" maxLength={40} value={host} onChange={e=>address(e.target.value)}/>
      </label>
      <label>InkCard 配对码
        <input className="input" type="password" autoComplete="off" spellCheck={false}
          ref={secret} placeholder="粘贴 64 位配对码" maxLength={96}/>
      </label>
      <div className="actions">
        <button className="btn btn-primary" disabled={standby||!host.trim()} onClick={pair}><Usb/>{a.homeReady?'替换配对':'写入卡片'}</button>
        <button className="btn" disabled={!!busy} onClick={()=>void send('read')}><RefreshCw/>读取状态</button>
        {a.homeReady&&<button className="btn danger" disabled={standby} onClick={()=>confirm('移除上报配对',
          '移除上报配对并停止发送，保留 Wi-Fi 设置。',()=>send('clear'),'移除配对',true)}>移除配对</button>}
      </div>
    </div>:<div className="soft">仅通过已配对的 USB 连接写入与查看上报状态。</div>}
    <InfoLink path="/blob/main/docs/home-assistant.md">安装说明与集成下载</InfoLink></details>
  </Box>
}
