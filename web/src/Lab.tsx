import {useEffect,useState} from 'react'
import {Activity,ArrowRight,Download,FileCheck,FlaskConical,Folder,Play,RefreshCw,Square,Upload} from 'lucide-react'
import {Job,Plan,check,hpNames,jobStates,jobReasons,jobName,code,Type,fileName,u32} from './protocol'
import {Box,Row,HomeCheck,Choose,InfoLink} from './ui'
import {useCard,errorText} from './session'
import {useStorage,occupied,Storage} from './storage'
import {fetchBatch} from './capture'
import {modelLabels,humanSize,validate} from './media'
import {invoke,save} from './desktop'
const tags=['未标记','背景空气','目标样品']
const results=['尚未运行','识别中','已识别','没有可用模型','文件格式不符','模型配置错误','加热曲线不符','传感器异常','有效数据不足','未知气味','电量不足','已取消','采集完成']
function planned(plan:Plan){
  const n=plan.repeat*(plan.profile===3?2:1)
  if(plan.cycles===200)return n*30+' 分钟'
  const seconds=Math.ceil(plan.cycles*plan.repeat*[0,10.78,26.88,37.66][plan.profile])
  return (seconds>=60?Math.floor(seconds/60)+' 分 ':'')+seconds%60+' 秒'
}
function JobPanel(){
  const {dev,a,run,busy,previewing,confirm,setConnection}=useCard()
  const [plan,edit]=useState<Plan>({profile:1,cycles:200,tag:0,repeat:1})
  const [task,update]=useState<Job>()
  const [error,show]=useState(''), [file,select]=useState(''),[seg,part]=useState(1)
  const active=!!task&&task.state>0&&task.state<=3
  function field(k:keyof Plan,n:number){edit(p=>({...p,[k]:n}))}
  useEffect(()=>{
    if(busy)return
    let live=true,polling=false
    async function query(){
      if(polling||!live)return
      polling=true
      try{
        const t=await dev.job()
        if(live){update(t);show('')}
      }catch(e){if(live)show(errorText(e))}
      finally{polling=false}
    }
    query()
    const t=setInterval(query,active||a.running?4600:14500)
    return ()=>{clearInterval(t);live=false}
  },[dev,active,a.running,busy])
  const bad=!Number.isInteger(plan.cycles)||!Number.isInteger(plan.repeat)||plan.repeat<1||plan.repeat>48||plan.cycles!==200&&(plan.cycles<1||plan.cycles>60)
  function submit(){
    if(previewing)return setConnection(true)
    confirm('开始采集任务',tags[plan.tag]+' · '+hpNames[plan.profile]+' · '+planned(plan)+'（不含冷却和补采）。\n卡片会暂停空气监测，并在 TF 卡新目录中保存结果。可断开客户端，请勿拔卡或断电。',()=>{
      run('创建采集任务',async()=>{
        const id=crypto.getRandomValues(new Uint32Array(1))[0]%0x0fffffff+1
        const res=await dev.job(1,id,plan)
        update(res);select(jobName(res.id));part(1)
        return '任务已接收 · '+jobName(res.id)
      })
    },'开始采集')
  }
  function stop(){
    if(!task||!task.id)return
    confirm('停止 '+jobName(task.id),'保留 TF 卡上已经完成的周期。未完成的批次需要单独检查，不会自动成为训练样本。',()=>{
      run('申请停止',async()=>{update(await dev.job(2,task.id));return '已申请停止，请等卡片完成当前写入'})
    },'停止',true)
  }
  const find=file.trim().toUpperCase()||jobName(task?.id||0)
  function get(){
    run('校验与导出批次',async(signal,p)=>{
      check(/^J[0-9A-F]{7}$/.test(find),'请输入以 J 开头的八位任务号')
      const data=await fetchBatch(dev,parseInt(find.slice(1),16),seg,p,signal)
      const name=find+'-B'+String(seg).padStart(3,'0')+'-'+hpNames[data.profile]+(data.partial?'-partial':'')+'.csv'
      await save(name,data.bytes,'text/csv')
      return (data.partial?'只导出了已完成的周期 · ':'')+data.count+' 个周期校验通过'
    },{cancel:true,refresh:false,cycles:true})
  }
  const disabled=!previewing&&(!task?.tf||!task.ready||!!error||!!a.page||!!a.view||active)
  const unavailable=error||!task?'暂未取得采集状态':!task.tf?'未检测到 TF 卡':a.page||a.view?'请回到空气主页':!task.ready?'传感器或卡片尚未就绪，请等待冷却后再试':''
  return <>
    <Box heading="TF 采集任务" kicker="BME690" action={<button className="btn btn-sm btn-square" aria-label="查询任务" disabled={!!busy} onClick={()=>run('正在读取采集状态',async()=>update(await dev.job()))}><RefreshCw/></button>}>
      <div className="stack">
        {error&&<div className="warn">{error}</div>}
        {task&&<div className="jobBox"><div className="flexline"><strong>{jobStates[task.state]}</strong><span className="mono">{jobName(task.id)}</span></div>
          {task.id>0&&<>
            <div className="flexline"><span>{hpNames[task.profile]} · {tags[task.tag]}</span><span>批次 {task.segment} / {task.repeat*(task.profile===3?2:1)}</span></div>
            {task.cycles!==200&&<progress className="progress" value={task.total} max={task.cycles*task.repeat*(task.profile===3?2:1)}/>}
            <div className="flexline"><span>有效 {task.total} 轮</span><span>排除 {task.rejected} 轮</span></div>
            {task.reason>0&&<p>{jobReasons[task.reason]||'未完成'}</p>}
          </>}
          {!task.id&&<p>{previewing?'连接后可把任务交给卡片。':unavailable||'就绪，采集时可以断开连接。'}</p>}
        </div>}
        {active?<button className="btn" disabled={!!busy} onClick={stop}><Square/>停止任务</button>:<>
          <div className="formGrid">
            <label>加热曲线<select className="select" onChange={e=>field('profile',+e.target.value)} value={plan.profile}>{hpNames.slice(1).map((h,i)=><option key={i} value={i+1}>{h}</option>)}</select></label>
            <label>样品标记<select className="select" value={plan.tag} onChange={e=>field('tag',+e.target.value)}>{tags.map((s,i)=><option key={i} value={i}>{s}</option>)}</select></label>
            <label>每条曲线<select className="select" value={plan.cycles===200?200:1} onChange={e=>field('cycles',+e.target.value===200?200:10)}>
              <option value={200}>连续 30 分钟</option><option value={1}>按有效周期</option>
            </select></label>
            <label>重复次数 · 1–48<input className="input" type="number" min="1" max="48" step="1" value={plan.repeat||''} onChange={e=>field('repeat',+e.target.value)}/></label>
            {plan.cycles!==200&&<label>每批有效周期 · 1–60<input className="input" type="number" max="60" min="1" value={plan.cycles||''} onChange={e=>field('cycles',+e.target.value)}/></label>}
          </div>
          <div className="soft">加热采样约 <strong>{bad?'—':planned(plan)}</strong>，另需冷却和补采。空气监测会暂停。{plan.profile===3?'每次重复先采 HP-354，再采 HP-501。各批分开保存。':''}</div>
          {!previewing&&disabled&&!!task?.id&&<p>{unavailable}</p>}
          <button className="btn btn-primary" disabled={!!busy||bad||disabled} onClick={submit}><Play/>{previewing?'连接设备后采集':'开始采集'}</button>
        </>}
      </div>
    </Box>
    <details className="soft">
      <summary>采集参考</summary>
      <div className="actions">
        <InfoLink path="bosch-coffee">博世咖啡实验</InfoLink>
        <InfoLink path="bosch-record">博世采集指南</InfoLink>
      </div>
      <p>官方示例使用开发板。山岚用一颗 BME690，先选 HP-354。</p>
    </details>
    <Box heading="导出采集数据" kicker="CSV">
      <p>导出前自动校验每个周期。</p>
      <div className="formGrid"><label>任务号<input className="input" placeholder={task?.id?jobName(task.id):'J + 7 位十六进制'} maxLength={8} value={file} onChange={e=>select(e.target.value.toUpperCase())}/></label>
        <label>批次序号<input className="input" type="number" min="1" max="96" value={seg||''} onChange={e=>part(+e.target.value)}/></label></div>
      <div className="actions"><button className="btn" disabled={!!busy||active||previewing||!/^J[0-9A-F]{7}$/.test(find)||seg<1||seg>96||!Number.isInteger(seg)} onClick={get}><Download/>导出原始 CSV</button></div>
    </Box>
  </>
}
function Models({s}:{s:Storage}){
  const {dev,a,action,confirm,previewing,run,busy,isNative}=useCard()
  const [pack,select]=useState<Uint8Array>()
  const box=a.model
  const exists=occupied(s.files,6)
  const scan=()=>confirm('开始一次识别','请保持现场环境不变。识别期间会暂停空气监测，结束后需要冷却。',()=>action(17),'开始识别')
  const label=box.state===2&&box.label?box.label:results[box.state]||'等待结果'
  return <>
    <div className="flexline flex-wrap gap-2">
      {isNative?<button className="btn btn-neutral" disabled={!!busy||a.running} onClick={()=>run('打开样本与训练',async()=>{await invoke('Navigate',true)},{refresh:false})}><Folder/>样本与训练<ArrowRight/></button>:<small className="quiet">训练模型请用 Windows 客户端</small>}
      <InfoLink path="/blob/main/docs/lab.md">气味训练教程</InfoLink>
    </div>
    <Box heading="气体识别" kicker="MODEL" action={s.refetch}>
      <div className="prediction"><Activity/><strong>{previewing?'等待设备':label}</strong>
        <small>{box.id?'最近模型 · '+code(box.id):'暂无识别记录'}</small></div>
      {s.state||<>
        <Row name="TF 模型">{exists?humanSize(s.files!.sizes[6]):'未安装'}</Row>
        {!!a.builtin&&<Row name="内置模型">{code(a.builtin)}</Row>}
        {exists&&<div className="stored"><button className="entry" disabled={s.blocked} onClick={()=>run('检查在用模型',async(signal,p)=>{
          select(validate(6,await dev.transfer(6,0,null,p,signal)))
        },{cancel:true})}><FileCheck/>读取模型信息</button>{s.tools(6)}</div>}
      </>}
      {!previewing&&box.state===9&&<p>本次数据不足以判断类别。</p>}
      <div className="actions"><button className="btn" disabled={!!busy} onClick={()=>action(4)}>打开页面</button>
        <button className="btn btn-neutral" disabled={previewing||!!busy||!s.home||!!a.running} onClick={scan}><FlaskConical/>识别一次</button></div>
    </Box>
    <Box heading="模型文件" kicker="ICM3 / ICL1">
      <Choose accept=".bin,.icm,.icl" disabled={!!busy} pick={f=>run('检查模型包',async()=>{
        select(undefined);check(f.size===2141||f.size===356,'请选择已打包的 ICM3 或 ICL1 文件')
        const data=validate(6,new Uint8Array(await f.arrayBuffer()));select(data)
      },{refresh:false})}>选择模型包<small>检查标签、封装和 CRC</small></Choose>
      {pack&&<>
        <Row name="算法">{pack.length===2141?'Bosch BSEC 配置':'山岚本机分类器'}</Row>
        <Row name="输出顺序">{modelLabels(pack).join(' · ')}</Row>
        <Row name="校验值">{code(u32(pack,pack.length-4))}</Row>
      </>}
      <p>先导出旧模型，再安装加热曲线相同的新模型。</p>
      <div className="actions"><button className="btn btn-primary" disabled={!pack||s.blocked||!s.writable} onClick={()=>s.putFiles(async()=>[{t:6,bytes:pack!}],exists?[fileName(6)]:[])}><Upload/>{previewing?'预览写入':'安装模型'}</button></div>
    </Box>
    <Box heading="环境日志">
      {([7,8] as Type[]).map(t=><div className="stored" key={t}><span className="entry">{fileName(t)}</span>
        {occupied(s.files,t)?<><small className="quiet">{humanSize(s.files!.sizes[t])}</small>{s.tools(t)}</>:<small className="quiet">暂无记录</small>}</div>)}
    </Box>
  </>
}
export function Lab(){
  const s=useStorage()
  return <><HomeCheck title="开始采集或识别前需要回到空气主页"/><div className="split balance">
    <div className="stack"><JobPanel/></div><div className="stack"><Models s={s}/></div>
  </div></>
}