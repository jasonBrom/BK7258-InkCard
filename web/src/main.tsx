import {createRoot} from 'react-dom/client'
import {useEffect,useState} from 'react'
import {Activity,ArrowRight,ArrowUpRight,BatteryCharging,BatteryMedium,Bluetooth,BookOpen,Box,ChevronsUp,CircuitBoard,FlaskConical,Gamepad2,Github,Images,Link2,Menu,Nfc,PlugZap,Settings2,ShieldCheck,Unplug,Usb,Wifi,X} from 'lucide-react'
import {version as appVersion} from '../package.json'
import {Overlays,InfoLink} from './ui'
import {Provider,useCard} from './session'
import {flash,power,source} from './data'
import {Home} from './Home'
import {Library} from './Library'
import {Lab} from './Lab'
import {Preferences,NFC,Upgrade} from './Tools'
import './style.css'
import './pages.css'

const sections=[
  ['overview','设备总览',Activity,'环境监测与屏幕控制'],
  ['gallery','相框',Images,'转换照片并管理 TF 相册'],
  ['reader','电子书',BookOpen,'正文与封面'],
  ['games','游戏模块',Gamepad2,'TF 游戏库'],
  ['gas','气体实验室',FlaskConical,'气体指纹与识别模型'],
  ['nfc','NFC 标签',Nfc,'一碰连接与标签内容'],
  ['settings','设备设置',Settings2,'语音、环境校准与 Home Assistant'],
  ['upgrade','固件升级',ChevronsUp,'校验与安装'],
] as const
const current=()=>Math.max(0,sections.findIndex(x=>x[0]===location.hash.slice(1)))
function Shell(){
  const {a,previewing,dev,isNative,busy,connection,setConnection,issue,notice,run,refresh,action}=useCard()
  const [page,go]=useState(current)
  const [drawer,toggle]=useState(false)
  useEffect(()=>{
    const navigate=()=>{
      if(busy){history.replaceState(null,'','#'+sections[page][0]);notice('请等待当前操作完成');return}
      go(current());toggle(false);window.scrollTo({top:0})
    }
    const escape=(e:KeyboardEvent)=>{if(e.key==='Escape')toggle(false)}
    window.addEventListener('hashchange',navigate)
    window.addEventListener('keydown',escape)
    return ()=>{window.removeEventListener('hashchange',navigate);window.removeEventListener('keydown',escape)}
  },[page,busy])
  useEffect(()=>{document.title=sections[page][1]+' · 山岚 InkCard'},[page])
  const connect=()=>{toggle(false);setConnection(true)}
  const Power=a.charging?BatteryCharging:a.usb?PlugZap:BatteryMedium
  const Device=previewing?Box:dev.link.name.includes('蓝牙')?Bluetooth:dev.link.name.includes('Wi-Fi')?Wifi:Usb
  return <div className="shell">
    {drawer&&<button className="veil" aria-label="关闭菜单" onClick={()=>toggle(false)}/>}
    <aside className={'rail '+(drawer?'open':'')}>
      <div className="brand"><img width="41" height="41" className="object-contain" src="./mark.svg" alt=""/><span>InkCard<small>山岚  /  BK7258</small></span><button className="miniMenu" onClick={()=>toggle(false)} aria-label="关闭导航"><X/></button></div>
      <nav aria-label="管理菜单">
        {sections.map(([key,name,Icon],i)=><div key={key}>
          {[0,1,4,6].includes(i)&&<div className="category">{['工作台','内容管理','','','感知与连接','','系统'][i]}</div>}
          <a href={'#'+key} aria-current={page===i?'page':undefined} onClick={()=>toggle(false)}>
            <Icon/>{name}<span>{String(i+1).padStart(2,'0')}</span>
          </a>
        </div>)}
      </nav>
      <footer>
        <div className="localStatus"><ShieldCheck/> 本机处理</div>
        {isNative?<InfoLink path="">项目仓库</InfoLink>:<a href={source} target="_blank" rel="noreferrer"><Github/>项目仓库<ArrowUpRight/></a>}
        <div className="micro flex items-center justify-between"><span>VER. {appVersion}</span><span>{isNative?'WINDOWS':'WEB'}</span></div>
      </footer>
    </aside>
    <div className="canvas">
      <header className="topbar"><div className="crumbs">
        <button className="miniMenu" onClick={()=>toggle(true)} aria-label="打开导航"><Menu/></button>
        <CircuitBoard className="crumbIcon"/><strong>山岚</strong><span className="slash">/</span><span>{isNative?'DESKTOP':'WEB'}</span>
        <div className={'state '+(!previewing?'linked':'')}><i/>{previewing?'模拟预览':issue?'连接异常':dev.link.name}</div>
      </div>
      <div className="rightBox">
        <span className="power" title={power(a)}><Power/>{flash(a)}</span>
        <button className={'btn '+(previewing?'btn-primary':'btn-neutral')} disabled={!!busy||connection} onClick={connect}>
          {previewing?<><Link2/>连接设备</>:<><Unplug/>管理连接</>}
        </button>
      </div></header>
      <main key={page}>
        <div className="pageHeading">
          <div><span aria-hidden="true" className="number mono">{String(page+1).padStart(2,'0')}</span>
            <h1>{sections[page][1]}</h1>
            <span className="hidden font-mono text-xs tracking-[.14em] text-base-content/65 sm:inline-block">{sections[page][0].toUpperCase()}</span></div>
          <div className="unitStatus"><Device/>{previewing?'模拟数据 · 不写入设备':('固件 '+a.firmware+' · '+power(a))}</div>
        </div>
        {issue&&<div className="warn flexline" role="alert"><span>连接未更新 · {issue}</span><button className="btn btn-sm" disabled={!!busy} onClick={()=>run('重新读取',async()=>{await refresh()},{refresh:false})}>重试</button></div>}
        {!issue&&!previewing&&a.view===37&&<div className="warn flexline" role="status">
          <span>{a.ownerScreen===1?'设备管理已连接。回到空气页后即可遥控和写入文件。':a.ownerScreen===2?'卡片正在等待配对确认，请先核对卡片上的申请。':'请在卡片上按住中键 2 秒，返回空气主页。'}</span>
          {a.ownerScreen===1&&<button className="btn btn-sm" disabled={!!busy} onClick={()=>action(0)}>返回空气页</button>}
        </div>}
        {a.confirm===1&&<div className="warn">请在 45 秒内核对卡片上的申请，短按中键确认或长按取消。</div>}
        {a.running&&page!==4&&<a href="#gas" className="warn flexline">TF 卡采集中 · 空气监测已暂停<span>查看进度 <ArrowRight/></span></a>}
        {page===0?<Home/>:page<4?<Library key={page+'-'+dev.link.name} mode={page}/>:page===4?<Lab key={dev.link.name}/>:page===5?<NFC key={dev.link.name}/>:page===6?<Preferences key={dev.link.name}/>:<Upgrade key={dev.link.name}/>}
      </main>
    </div>
    <Overlays/>
  </div>
}
createRoot(document.getElementById('root')!).render(<Provider><Shell/></Provider>)
