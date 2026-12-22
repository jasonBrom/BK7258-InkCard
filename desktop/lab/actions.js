"use strict";
let playTimer=0,chosen='',pendingPlan=null;
function stopPlay(){clearInterval(playTimer);playTimer=0}
function scrub(n){
 state.pointer=n;showChart();
 if($('position')){$('position').innerHTML=n+' <small>/ '+state.example.length+' 轮</small>';$('scrub').value=n}
 if($('quality'))$('quality').innerHTML=qualityHTML();
 if($('pointCard'))$('pointCard').innerHTML=pointHTML()
}
function setup(create){
 const p=create?{Name:'',Labels:[],Target:90,Background:-1}:project;
 const names=p.Labels||[];
 const fixed=!create&&samples.some(r=>r.Plan.Role!=='unmarked'||r.Issue);
 const n=Math.max(2,names.length),disabled=fixed?'disabled':'';
 modal(create?'新建实验项目':'项目设置',`<div class="fieldset">
 ${field('项目名称',`<input id="title" maxlength="48" value="${esc(p.Name)}" placeholder="为这次实验命名">`)}
 <div class="duo">${field('分类数量',`<select id="nclass" ${disabled}>${[2,3,4].map(i=>opt(i,i+' 类',n)).join('')}</select>`)}
 ${field('背景空气类别',`<select id="background" ${disabled}>${opt(-1,'暂不设定',p.Background)}${[0,1,2,3].map(i=>opt(i,'类别 '+(i+1),p.Background)).join('')}</select>`)}</div>
 <div class="duo">${[0,1,2,3].map(i=>`<div id="namebox${i}" ${i>=n?'hidden':''}>${field('类别 '+(i+1),`<input id="name${i}" maxlength="10" value="${esc(names[i])}" placeholder="输入真实名称" ${disabled}>`)}</div>`).join('')}</div>
 <p class="hint">${fixed?'已有标记记录。为保护标签和模型对应关系，类别已锁定。可新建项目测试其他气味。':'每个名称 1–10 个常用汉字、英文或半角字符。建议指定一个日常背景类。'}</p>
 ${field('精确率与召回率的 95% 置信下限目标',`<input id="targetPct" type="number" min="50" max="99" step="1" value="${p.Target}">`,'50–99 %')}
 <p class="hint" id="needCount"></p>
 ${note('更改目标只影响后续创建的模型。验证和写入时会对照当前设置，保留旧模型的原始判据。样本、模型和报告仅保存在本机。')}
 </div>`,btn(create?'create':'configure',create?'创建项目':'保存设置','check','primary'));
 updateSetup()
}
function updateSetup(){
 const n=+$('nclass').value;
 for(let i=0;i<4;i++){$('namebox'+i).hidden=i>=n;$('background').options[i+1].disabled=i>=n}
 if(+$('background').value>=n)$('background').value=-1;
 let t=+$('targetPct').value;
 $('needCount').textContent=t>=50&&t<100?'按 Wilson 95% 区间，即使全部识别正确，每类和外部干扰组各至少需要 '+Math.ceil(3.841458820694124*t/(100-t))+' 件独立验证样本才能达到这个下限。':'请输入 50–99 之间的整数。'
}
function guide(){
 modal('实验指南',`<div class="stack"><div class="tasks">
 ${task('01','先固定采集条件','用同一传感器、相同摆放距离、容器、供电与气流。先让传感器在背景空气中稳定，比较同一步骤的温湿度和气阻。不要向传感器吹气或喷洒液体。')}
 ${task('02','记录真实的类别和实物编号','同一件样品、同一份气源或同一次暴露始终使用同一编号。换件、换天、随机交替类别，安排日常背景和空容器对照。每种条件尽量取得至少 50 个完整周期。')}
 ${task('03','先分组，后训练','完整批次专用于训练或验证。每一类都留出未用于训练的新实物，未知气味用外部干扰组。每件样品的首批决策只计一次。用过的验证样本不要拿去调参。')}
 ${task('04','查看 10 步指纹','HP-354 的步长不同。相邻周期第 1 步之间约 10.78 秒，气阻使用对数刻度。经 CRC、硬件计数和时间间隔校验后才显示。只有训练可以剔除预热。验证从起点计，保留原始文件。')}
 ${task('05','选训练方式','博世路径导出 Raw 目录，在 AI-Studio Desktop 3.2.1 建立单传感器 BME690 分类项目。核对按步骤设置和数据丢弃情况，可把博世导出的 .bmespecimen 选回训练快照核对，再导出 BSEC 3.3.0.1。也可以直接在本机训练独立的 ICL1 分类器。')}
 ${task('06','确认通道和现场表现','标签 0 表示未标记，1–3 是每批的事件编号。设备输出名称按训练软件的真实通道顺序设置。留出样本不够时只允许显式工程试用。温湿度、传感器老化或气体混合会改变表现。')}
 </div>${note('HP-354 与空气监测共用一颗 BME690。开始后空气读数暂停，结束后约 30 秒重启空气采样，IAQ 和 eCO₂ 还需等待算法重新稳定。支持新版记录工具的共享模式。普通串口工具需先释放 USB。','warm')}<p class="hint">模型不能作为一氧化碳、硫化氢等危险气体报警器，也不提供真实 CO₂ 浓度。</p></div>`,'',true)
}
function askBosch(){
 modal('核对博世分类通道',`<div class="fieldset">
 ${field('本模型使用的训练快照',`<select id="snap">${home.Exports.map(x=>opt(x.ID,tagTime(x.Created)+(x.Layout==='session'?' · 按批次':' · 按连续片段')+' · '+x.ID.slice(0,8),home.Exports[0].ID)).join('')}</select>`)}
 ${note('请按原厂训练结果的输出顺序选择类别。博世库能加载配置，只说明文件可用，无法单独证明类别映射正确。','warm')}
 <div class="duo">${labels.map((l,i)=>field('输出通道 '+(i+1),`<select id="ch${i}">${opt(-1,'请选择',-1)}${choices(labels,-1)}</select>`)).join('')}</div>
 <label class="check"><input type="checkbox" id="agree"><span>已按真值核对快照、类别数和通道顺序，导入的是自训 BME690 分类配置。</span></label>
 </div>`,btn('pickBosch','选择配置文件','up','primary'))
}
function confirmCapture(){
 const p=readPlan();planOK(p);state.draft=p;pendingPlan=p;
 modal('确认开始采集',`<div class="stack tight"><div class="summary">
 用途　${esc(purposes[p.Role])}<br>类别　${esc(purpose(p))}<br>实物编号　${esc(p.Group||'—')}<br>
 目标　${p.Goal===200?'连续 30 分钟，到时保存完整周期 · 电脑 + TF':p.Goal+' 个有效周期，约 '+spanTime(p.Goal)+' · 仅电脑'}<br>剔除开头 ${p.Trim} 轮，全部原始数据保留
 </div><div id="preScanModal">${preflightHTML()}</div>${note('采集会暂时中断空气监测。保持 USB 连接，勿翻页。可从软件中停止，冷却后先恢复温湿度采样，IAQ 与 eCO₂ 可能再等几分钟。','warm')}</div>`,btn('refreshBefore','刷新状态','replay','small')+btn('startNow','开始采集','play','primary'))
}
async function newModel(z){
 if(!z)return;
 state.model=z.Key;await reload();closeModal();go(3);tell('模型 '+z.ModelID+' 已保存，请使用独立样本验证')
}
async function act(a,key){
 switch(a){
 case 'view':stopPlay();if(state.mode!=='live')state.mode='live';go(key);break;
 case 'ambientMetric':ambientSelect(key);break;
 case 'ambientSpan':ambientSpan(key);break;
 case 'exportAir':{const path=await call(a);if(path)tell('本次连接的空气数据已保存到 '+path);break}
 case 'dismiss':closeModal();break;
 case 'manual':guide();break;
 case 'chart':state.kind=key;showChart();break;
 case 'settings':setup(false);break;
 case 'new':setup(true);break;
 case 'switch':stopPlay();await call('switch',{ID:key});reset();await reload();await pulse();go(0);break;
 case 'configure':case 'create':{
  const ls=Array.from({length:+$('nclass').value},(_,i)=>$('name'+i).value.trim());
  const obj={...project,Labels:ls,Name:$('title').value.trim(),Background:+$('background').value,Target:+$('targetPct').value};
  if(!obj.Name||ls.some(l=>!l))throw Error('请填写项目名称和所有类别');
  await call(a,{Project:obj});closeModal();stopPlay();reset();await reload();await pulse();go(0);tell('项目已保存');break}
 case 'example':case 'history50':stopPlay();state.example=await call(a==='example'?'boardExample':'example');state.field=a==='example';state.pointer=state.example.length;state.mode='example';state.kind='gas';go(0);break;
 case 'play':stopPlay();scrub(1);playTimer=setInterval(()=>{if(state.mode!=='example'||state.pointer>=state.example.length)return stopPlay();scrub(state.pointer+1)},390);break;
 case 'endReplay':{stopPlay();const d=state.mode==='record';state.mode='live';go(d?1:0);break}
 case 'filter':state.filter=key;render();break;
 case 'connect':case 'disconnect':{
  if(a==='connect'&&state.mode==='example'){stopPlay();state.mode='live'}
  try{await call(a)}finally{await pulse();render()}tell(live.Connected?'已验证配对卡片':'已释放 USB 串口');break}
 case 'diagnose':await openDiagnosis(key);break;
 case 'inspectTraining':showTrainingShape();break;
 case 'refreshBefore':
  try{await call('refresh')}finally{await pulse();updatePreflight()}
  break;
 case 'suggestGroup':useNewGroup();break;
 case 'collect':
  if(updateGroup(readPlan())){
   $('group').scrollIntoView({block:'center'});$('group').focus();$('group').select();break
  }
  confirmCapture();break;
 case 'startNow':{
  const button=document.querySelector('#dialogBody [data-act="startNow"]');
  const original=button.innerHTML;button.disabled=true;button.textContent='正在启动…';
  try{await call('collect',{Confirm:true,Plan:pendingPlan});closeModal();await pulse()}
  catch(err){
   button.disabled=false;button.innerHTML=original;
   if(String(err?.message||err).includes('编号「')){
    button.dataset.act='fixGroup';button.textContent='返回修改编号'
   }
   throw err
  }
  break}
 case 'fixGroup':
  closeModal();await reload();render();
  if($('group')){$('group').focus();$('group').select()}
  break;
 case 'cancel':await call('cancel');tell('正在安全停止任务…');break;
 case 'importJob':{
  const report=await call(a);if(!report)break;
  state.filter='all';await reload();go(1);
  const problems=report.Issues||[];
  modal('任务 '+esc(report.Name),`<div class="stack tight">
   <div class="summary">新增 ${report.Added} 批 · ${report.Cycles} 个周期<br>已入库 ${report.Existing} 批 · 跳过 HP-501 批次 ${report.Other}</div>
   <p>新样本保留为未标记。请核对实验记录，标记时沿用同一个实物编号、类别和用途。</p>
   ${problems.length?'<div class="hint">'+problems.map(x=>esc(x)).join('<br>')+'</div>':''}${btn('dismiss','完成','','primary')}</div>`);break}
 case 'import':case 'recover':{
  let z=await call(a,{ID:key});if(!z)return;
  state.filter='all';await reload();go(1);tell('已校验 '+z.Summary.Count+' 轮，暂存为未标记样本');break}
 case 'detail':state.detail=await call('sample',{ID:key});state.mode='record';state.kind='gas';go(0);break;
 case 'archive':{const p=await call(a,{ID:key});if(p)tell('原始记录已另存为 '+p);break}
 case 'annotate':{
  chosen=key;const r=byID(key);if(!labels.length){setup(false);break}
  const sibling=samples.find(x=>!x.Issue&&x.ID!==r.ID&&(x.JobBatch||r.JobBatch)&&x.Plan.Role!=='unmarked'&&x.Summary.Session===r.Summary.Session&&x.Summary.Board===r.Summary.Board&&x.Summary.Sensor===r.Summary.Sensor);
  const draft=sibling?{...r.Plan,Group:sibling.Plan.Group,Label:sibling.Plan.Label,Role:sibling.Plan.Role}:r.Plan;
  modal('标记实物样本',(sibling?'<p class="hint">已沿用同一任务的样本编号、类别和用途。请核对实物记录后再确认。</p>':'')+planFields(draft,true)+`<label class="check top16"><input id="agree" type="checkbox"><span>我有这批样本的实物记录。确认用途和类别后将锁定，避免验证数据混入训练。</span></label>`,btn('applyTag','确认标记','check','primary'));updatePlan();break}
 case 'applyTag':{
  const p=readPlan();planOK(p);if(p.Role==='unmarked')throw Error('请选择训练、独立验证或外部干扰');
  await call('annotate',{Plan:p,ID:chosen,Confirm:$('agree').checked});closeModal();state.filter='all';await reload();render();tell('标记已锁定，原始记录未修改');break}
 case 'specimens':{
  const v=await call(a,{ID:key});
  if(!v)break;
  showSpecimens(v);break}
 case 'export':case 'exportSessions':{
  const x=await call(a), n=x.Batches.reduce((a,b)=>a+b.Files.length,0), count=x.Counts.reduce((a,b)=>a+b,0);
  await reload();render();modal('训练快照已生成',`<div class="stack tight">${note(x.Batches.length+' 批训练记录，共 '+count+' 轮，已生成 '+n+' 对文件。独立验证、外部干扰和未标记记录已排除。')}<p class="path">${esc(x.Path)}</p><p>${x.Layout==='session'?'每批保留原始时间与缺口。仅用于逐轮特征。缺轮明细见 Audit。':'已在缺轮处拆分。同一次曝光的所有片段请保持同组。'}</p><p class="hint">按样本对应表在博世软件中分组。核对每批轮次后，使用「核对博世样本」检查导出的 .bmespecimen。</p><div class="actions">${btn('trainingFolder','快照目录','file','',x.ID)}${btn('rawFolder','打开 Raw','file','primary',x.ID)}</div></div>`);break}
 case 'mirror':case 'records':case 'openBatch':case 'trainingFolder':case 'rawFolder':case 'open':await call('open',{Mode:({mirror:'mirror',records:'records',openBatch:'batch',trainingFolder:'training',rawFolder:'raw'})[a]||key,ID:key});break;
 case 'ai':case 'dll':{const k=await call(a);if(k){await reload();render();tell('官方文件摘要匹配，路径已保存')}break}
 case 'launch':await call(a);break;
 case 'fit':await newModel(await call('fit'));break;
 case 'bosch':askBosch();break;
 case 'pickBosch':{
  const names=labels.map((_,i)=>labels[+$('ch'+i).value]);if(names.some(x=>!x)||new Set(names).size!==names.length)throw Error('每个通道必须选择不同的类别');
  await newModel(await call('bosch',{Training:$('snap').value,Names:names,Confirm:$('agree').checked}));break}
 case 'model':state.model=key;state.check=await call('check',{ID:key});render();break;
 case 'score':state.check=await call('score',{ID:state.model});render();tell('独立验证完成，已保存本次报告');break;
 case 'report':{let k=await call(a,{ID:state.model});if(k)tell('已保存 '+k);break}
 case 'scan':modal('运行板上识别',`<p>将短时中断空气监测。卡片选择可用模型进行一次识别，结果页会标明模型来源。不会保存为训练样本。结束后可在「空气监测」查看温湿度和 IAQ 的恢复时间。</p>`,btn('confirmScan','开始识别','play','primary'));break;
 case 'confirmScan':await call('scan',{Confirm:true});closeModal();await pulse();break;
 case 'modelFile':case 'drive':case 'upload':{
  if($('trial')&&!$('trial').checked)throw Error('本模型尚未通过验证，需先确认仅作工程试用');
  let k=await call(a,{ID:state.model,Mode:$('target').value,Confirm:true,Trial:!!$('trial')?.checked});
  if(k)modal(a==='modelFile'?'模型已另存':'模型回读通过',`<div class="stack tight">${note(esc(k.Path||k))}${k.Backup?`<p class="hint">上一个模型已保留在 ${esc(k.Backup)}</p>`:''}<p>请在卡片气体识别页使用新样本复测。</p></div>`);break}
 default:throw Error('暂不支持此操作')
 }
}
async function handle(action,key){
 if(state.locked)return;
 if(!action)return;
 state.locked=true;document.body.classList.add('busy');
 try{await act(action,key)}
 catch(e){failure(e);if(action==='switch')await reload()}
 finally{state.locked=false;document.body.classList.remove('busy')}
}
document.addEventListener('click',e=>{
 const b=e.target.closest('button[data-act]');if(b&&!b.disabled)handle(b.dataset.act,b.dataset.key)
});
document.addEventListener('input',e=>{
 const id=e.target.id;
 if(id==='goal')e.target.dataset.edited='1';
 if(id==='role'&&$('goal')&&!$('goal').disabled&&!$('goal').dataset.edited){
  if(['test','unknown'].includes(e.target.value)&&+$('goal').value===50)$('goal').value=5;
  else if(e.target.value==='train'&&+$('goal').value===5)$('goal').value=50;
 }
 if(id==='scrub'){stopPlay();scrub(+e.target.value);return}
 if(['nclass','targetPct'].includes(id))updateSetup();
 if($('role')&&(e.target.closest('.control')||e.target.closest('dialog'))){
  updatePlan();if(!e.target.closest('dialog'))state.draft=readPlan()
 }
});
document.addEventListener('change',e=>{
 if(['role','label','group','duration'].includes(e.target.id)){
  updatePlan();if(!e.target.closest('dialog'))state.draft=readPlan()
 }
 if(e.target.id==='target')renderBoard();
 if(e.target.id==='project')handle('switch',e.target.value);
 if(e.target.id==='model')handle('model',e.target.value);
 if(e.target.id==='role'&&['test','train'].includes(e.target.value)&&!labels.length&&!$('modal').open){
  e.target.value='unmarked';state.draft=readPlan();updatePlan();handle('settings','')
 }
});
async function start(){
 document.querySelectorAll('[data-icon]').forEach(el=>el.outerHTML=icon(el.dataset.icon));
 try{
  await reload();render();await pulse();document.documentElement.dataset.test='ready';
  let slow=false;
  setInterval(()=>pulse().catch(failure),650);setInterval(()=>{slow=!slow;if(state.page===5||!slow)tick()},1600);
 }catch(e){$('main').innerHTML=note(esc(e.message||e),'red');document.documentElement.dataset.test='fail '+String(e)}
}
window.verifyClient=async()=>{
 document.documentElement.dataset.test='checking';
 try{
  await act('example');if(state.example.length!==5||!$('quality')?.textContent.includes('加热未稳定'))throw Error('合成批次校验失败');
  await act('history50');if(state.example.length!==50||!$('chart')||!$('chart').querySelector('path'))throw Error('合成曲线未加载');
  await act('endReplay');
  for(let i=1;i<5;i++){go(i);if(!document.querySelector('h1'))throw Error('缺少工作页 '+i)}
  go(0);
  if(groupKey(' １ ')!=='1'||!$('groupMessage')||!$('suggestGroup'))throw Error('实物编号表单异常');
  setup(true);if(!$('nclass'))throw Error('缺少类别设置');closeModal();
  document.documentElement.dataset.test='pass'
 }catch(e){document.documentElement.dataset.test='fail '+String(e)}
};
start();

function showSpecimens(t){
 modal('博世样本反向核对',`<div class="stack tight">${note(t.Complete?'本次选择的有效测点与完整训练快照逐轮匹配。':'未完全覆盖或存在差异，请按对应表检查区间与所选文件。',t.Complete?'green':'warm')}
 <div class="metricgrid">${metric('匹配轮次',t.Matched+' / '+t.Expected)}${metric('未匹配到',t.Expected-t.Matched)}${metric('重复选中',t.Duplicate)}${metric('混合类别',t.Mixed,'份')}</div>
 <div class="hint">已丢弃 ${t.Dropped} 轮　·　不完整或错误 ${t.Incomplete} 轮　·　数值不符 ${t.Foreign} 轮</div>
 <div class="scroll"><table><thead><tr><th>样本文件</th><th>记录对应类别</th><th>匹配</th><th>异常</th><th>时间基准</th></tr></thead><tbody>
 ${t.Files.map(f=>`<tr><td>${esc(f.File)}</td><td>${esc(f.Labels?.join('、')||'—')}</td><td>${f.Matched}</td><td>${f.Dropped+f.Duplicate+f.Foreign+f.Incomplete}</td><td>${f.RelativeTime?'归零后加 '+esc(f.OffsetMS)+' ms':'设备原值'}</td></tr>`).join('')}</tbody></table></div>
 <p class="hint">按每轮十步的时间、气阻、温湿度和压力核对。对归零的 3.2.1 样本，仅允许文件内所有测点使用同一个时间偏移。仍须核实实际气味、训练分组与通道顺序。</p><div class="actions">${btn('open','本机核对报告','file','','audits')}</div></div>`,'',true)
}
