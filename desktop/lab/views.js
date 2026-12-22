"use strict";
const currentModel=()=>models.find(m=>m.Key===state.model);
const byID=id=>samples.find(r=>r.ID===id);
const purpose=p=>p.Role==='unknown'?'外部干扰':labels[p.Label]||'未标记';
const defaultPlan=()=>({Role:'unmarked',Label:-1,Group:'',Note:'',Board:1,Sensor:1,Trim:0,Goal:live.Connected&&live.Air?.Timed===false?50:200});
function planFields(a,edit=false){
 const timed=!edit&&a.Goal===200;
 const classified=['train','test'].includes(a.Role);
 return `<div class="fieldset">
 ${!labels.length&&!edit?`<div class="legendBox">${icon('layers')}<div class="grow"><b>尚未设置类别</b><small>可先采集未标记指纹。</small>${btn('settings','设置 2–4 个类别','', 'link')}</div></div>`:''}
 <div class="${labels.length?'duo':''}">${field('数据用途',`<select id="role">${roles(a.Role)}</select>`)}
 <div id="labelRow" ${classified?'':'hidden'}>${field('真实类别',`<select id="label">${opt(-1,'请选择',a.Label)}${choices(labels,a.Label)}</select>`)}</div></div>
 <div id="groupRow" ${a.Role==='unmarked'?'hidden':''}>${field('实物样本编号',`<input id="group" aria-describedby="groupMessage" list="knownGroups" autocomplete="off" maxlength="48" placeholder="同一件样本沿用相同编号" value="${esc(a.Group)}">`)}
 <datalist id="knownGroups"></datalist>
 <div class="groupHelp"><span id="groupMessage" role="status"></span>
 <button type="button" id="suggestGroup" data-act="suggestGroup" hidden></button></div></div>
 ${edit?'':`<div>${field('采集方式',`<select id="duration">${opt(200,'30 分钟 · 电脑 + TF',timed?200:0)}${opt(0,'按轮数 · 仅电脑',timed?200:0)}</select>`)}</div>`}
 <div class="duo">
 <div id="roundRow" ${timed?'hidden':''}>
 ${field(edit?'已有周期':'目标周期',`<input type="number" id="goal" min="1" max="${edit?a.Goal:60}" value="${timed?50:a.Goal}" ${edit?'disabled':''}>`,edit?'轮':'1–60 轮')}</div><div id="timeRow" ${timed?'':'hidden'}><p class="hint">单颗 · 约 167 轮</p><b>到时自动结束</b></div>
 ${field('剔除预热',`<input type="number" id="trim" min="0" max="${Math.max(0,a.Goal-1)}" value="${a.Trim}">`,'轮')}
 </div>
 <p id="holdout" class="hint" hidden>验证从首轮开始。普通模型最多 5 轮、90 秒，采用长预热策略的模型最长 138 秒。预热轮次不能删除。</p>
 ${edit?'':`<div class="spread hint"><span>预计采集时长</span><b class="mono" id="eta">${spanTime(a.Goal)}</b></div>`}
 ${field('实验备注',`<input id="memo" value="${esc(a.Note)}" maxlength="220" placeholder="如摆放距离、室内条件">`,'选填')}
 ${edit?'':`<details><summary>设备代号与记录方式</summary><div class="duo">${field('板号',`<input id="board" value="${a.Board}" type="number" min="1" max="4294967295">`)}${field('传感器号',`<input id="sensor" value="${a.Sensor}" type="number" min="1" max="2147483646">`)}</div><p class="hint top8">同一颗传感器沿用相同代号。逐轮校验并写入本地文件。</p></details>`}
 </div>`
}
function updatePlan(){
 if(!$('role'))return;
 const marked=['train','test'].includes($('role').value);
 $('labelRow').hidden=!marked;$('groupRow').hidden=$('role').value==='unmarked';
 const timed=$('duration')?.value==='200';
 if($('roundRow'))$('roundRow').hidden=timed;
 if($('timeRow'))$('timeRow').hidden=!timed;
 if($('eta'))$('eta').textContent=timed?'30 分钟':+$('goal').value>=1&&+$('goal').value<=60?spanTime(+$('goal').value):'—';
 if($('trim')){
  const test=['test','unknown'].includes($('role').value);
  $('trim').max=Math.max(0,+$('goal').value-1);
  $('trim').disabled=test||timed;if(test||timed)$('trim').value=0;
  if($('holdout'))$('holdout').hidden=!test
 }
 const conflict=updateGroup(readPlan());
 updatePreflight();
 if($('start')){
  const caption=conflict?'修改冲突编号':'开始采集';
  if($('startText').textContent!==caption)$('startText').textContent=caption;
  $('start').disabled=!!live.Busy||!live.Connected||!live.Air?.Ready;
  $('startHint').textContent=conflict?'同一实物不能跨类别或用途。请先核对上方编号。':!live.Connected?'连接卡片后，在空气主页启动':!live.Air?.Ready?'等待卡片空闲，请确认位于空气主页':timed?(live.Air?.Timed?'保持 USB 连接，勿合盖。结束后自动保存博世原始文件和标签，TF 写入结果会显示在下方。':'定时双存需 3.0.12 固件，可选择按轮数采集'):'按轮采集只保存在电脑，实际用时可能更长'
 }
}
function readPlan(){
 const role=$('role').value,marked=['test','train'].includes(role);
 const plan={Role:role,Label:marked?Number($('label').value):-1,Group:$('group').value.trim(),Note:$('memo').value.trim(),Goal:$('duration')?.value==='200'?200:Number($('goal').value),Trim:Number($('trim').value),Board:Number($('board')?.value||1),Sensor:Number($('sensor')?.value||1)};
 return plan
}
function planOK(p){
 if(!Number.isInteger(p.Goal)||p.Goal<1||p.Goal>60&&p.Goal!==200&&$('board'))throw Error('需要 1–60 轮完整周期');
 if(!Number.isInteger(p.Trim)||p.Trim<0||p.Trim>=p.Goal)throw Error('剔除预热后至少留一整轮');
 if(['test','train'].includes(p.Role)&&!labels[p.Label])throw Error('请先设置并选择真实类别');
 if(p.Role!=='unmarked'&&!groupKey(p.Group))throw Error('给这件实物填写样本编号，后续重复测量沿用相同编号');
 const advice=groupAdvice(p);if(advice.blocked)throw Error(advice.message);
}
function envHTML(){
 const a=live.Air||{},extra=live.Extra||{},online=live.Connected&&live.HasAir;
 if(online && ['3.0.9','3.0.10','3.0.11','3.0.12','3.0.13','4.0.0','4.0.1','4.0.2','4.0.3','4.0.4','4.0.5','4.0.6'].includes(extra.Version)){
 const m=currentAmbient();
 return section('环境读数',btn('view','空气监测','breeze','link','5'))+
 `<div class="metricgrid top16">${metric('温度',airFmt(m.t,2),'℃')}${metric('相对湿度',airFmt(m.h),'%')}${metric('IAQ',airFmt(m.iaq),m.gas?'L'+m.grade:'')}${metric('eCO₂ 估算',airFmt(m.eco,0),'ppm')}</div>
 <div class="spread top16 hint wrap"><span ${m.seq?'data-am-now':''}>${esc(m.stage)}　${m.seq?airClock(m.stamp):''}</span>
 <span>TVOC 等效　${m.voc==null?'—':airFmt(m.voc,0)+' ppb'+(m.outside?' · 仅供参考':'')}</span></div>
 <p class="hint top8">${esc(m.gas?'eCO₂ 由气体响应估算，非 CO₂ 实测。':m.explain)}</p>`
 }
 const good=online&&a.Fresh&&a.Valid&&!live.Busy;
 const ready=online&&a.Fresh&&!live.Busy;
 return section('环境读数',`<span class="hint">${!live.Connected?'等待连接':live.Busy?'扫描期间暂停':!online?'等待本次读数':a.Fresh?'更新于 '+new Date(live.Updated).toLocaleTimeString('zh-CN',{hour12:false}):'等待有效数据'}</span>`)+
 `<div class="metricgrid top16">${metric('温度',good?num(a.Temperature,2):'—','℃')}${metric('相对湿度',good?num(a.RH):'—','%')}${metric('IAQ',ready&&a.IAQ10>=0?num(a.IAQ10/10):'—',ready&&a.IAQ10>=0?'L'+a.Grade:'')}${metric('eCO₂ 估算',ready&&extra.EValid&&extra.Serial===a.Serial?extra.PPM:'—','ppm')}</div>
 <div class="spread top16 hint wrap"><span>TVOC 等效值　${ready&&a.TVOC>=0?esc(a.TVOC)+' ppb · L'+a.TVOCGrade:'—'}</span><span>${online&&!extra.Available?'当前固件未提供 eCO₂':'eCO₂ 由气体响应估算，非 CO₂ 实测'}</span></div>${ready&&a.IAQ10<0?'<p class="hint top8">空气算法正在稳定，合格后才显示气体估算。</p>':''}`
}
function reasonHTML(v){
 if(!v||v.Rejected<0||v.Rejected==null)return '';
 const names=['漏步或错序','加热未稳定','ADC 触及量程','无效读数','时序异常'];
 const txt=v.Reasons&&v.HasReasons!==false?v.Reasons.map((a,i)=>a>0?names[i]+' '+a:'').filter(Boolean).join('　·　'):'';
 const tries=Number.isSafeInteger(v.ReadRetries)&&v.ReadRetries>0?'　·　USB 重读 '+v.ReadRetries+' 次':'';
 return `<p class="hint top8">设备排除 ${v.Rejected} 轮${v.Rejected?'　·　'+(txt||'无原因明细'):''}${tries}</p>`;
}
function progressHTML(){
 if(live.Mode==='scan'){
  const a=live.HasAir?live.Air:null;
  return '<div class="spread"><b>'+esc(live.Message||'等待卡片确认')+'</b>'+badge('USB','green')+'</div>'+
  (a?'<p class="hint">已完成 '+esc(a.Complete)+' 轮，排除 '+esc(a.Rejected)+' 轮，连续同类票 '+esc(a.Votes)+' 张</p>':'')+
  '<p class="hint">识别期间暂停空气监测。停止等待后，仍可在卡片上取消识别。</p>'+btn('cancel','停止等待','stop','warn wide')
 }
 const p=live.P||{},ok=p.Accepted||0,total=live.Goal||1;
 const timed=total===200,ms=p.Archive?.ElapsedMS||0,sec=Math.max(0,Math.ceil((1800000-ms)/1000));
 const left=String(Math.floor(sec/60)).padStart(2,'0')+':'+String(sec%60).padStart(2,'0');
 return `<div class="spread"><b>${esc(live.Message||'正在采集')}</b>${badge('USB','green')}</div>
 <div class="progress"><div class="counter">${timed?left:ok} <small>${timed?'剩余 · '+ok+' 轮有效':'/ '+total+' 轮'}</small></div>
 <div class="bar"><b style="width:${Math.min(100,timed?ms/18000:100*ok/total)}%"></b></div>
 <p class="hint">${live.Mode==='collect'?'已校验 '+10*ok+' 个测点':''}</p>${live.Mode==='collect'?reasonHTML(p):''}
 <div class="hint">${live.Mode==='scan'?'请等待卡片识别结束。停止等待后如要中止识别，请使用板上按键。':'约每 10.78 秒完成一轮。检测到异常时，卡片会跳过不完整周期。'}</div>
 ${live.Mode==='upload'?'':btn('cancel',live.Mode==='scan'?'停止等待':'停止采集','stop','warn wide')}</div>`
}
function qualityHTML(){
 let a=activeData();if(!a.length)return '';
 const delta=compareFirst(a),miss=a.at(-1).Seq-a[0].Seq+1-a.length;
 return section('周期完整性',badge(a.length+' 轮通过 CRC','green'))+
 `<div class="top16">${heat(a)}</div>${reasonHTML(state.mode==='record'?state.detail.Record:state.mode==='example'?{Rejected:a.at(-1).Seq-a.length,Reasons:state.field&&a.length>1?[0,1,0,0,0]:null}:live.Busy?null:live.P)}
 <div class="spread top8 hint wrap"><span>绿色为完整周期，橙色为轮次间断</span><span>中间缺 ${miss} 轮</span></div>
 <div class="divider top16"></div><div class="duo top12"><div><div class="hint">同一步骤温度变化</div><h2>${a.length>1?plus(delta[0])+' ℃':'—'}</h2></div><div><div class="hint">相对湿度变化</div><h2>${a.length>1?plus(delta[1])+' 个百分点':'—'}</h2></div></div><p class="hint top8">首尾各 ${delta[2]} 轮的第 1 步中位数对比。加热时的读数会受传感器自身温升影响。</p>`
}
function capturePage(){
 const demo=state.mode==='example',detail=state.mode==='record',historic=demo||detail;
 const t=demo?'模拟回放':detail?'样本详情':'实时采集';
 const h=heading(t,demo?(state.field?'2026.12.19　/　3.0.6　/　未标记 · 实板核验':'2026.12.18　/　未标记 · 历史对照'):detail?esc(purpose(state.detail.Record.Plan))+'　/　'+tagTime(state.detail.Record.Created):'BME690　/　单传感器　/　USB 采集',
 historic?btn('endReplay',detail?'返回样本库':'退出回放','back'):btn('example','模拟回放','replay','', '', live.Busy)+btn('import','导入 CSV','load','', '',live.Busy));
 let box=`<div class="card control stack">${section('采集设置',badge('HP-354'))}${planFields(state.draft||defaultPlan())}
 <div id="preScan" hidden></div><div><button id="start" data-act="collect" class="btn primary wide">${icon('play')}<span id="startText">开始采集</span></button><p class="hint top8" id="startHint"></p></div></div>`;
 if(historic){
  const z=detail?state.detail.Record:null;
  box=`<div class="stack"><div class="card stack tight">${section(demo?'回放进度':'采集记录',badge(demo?'只读':purposes[z.Plan.Role],demo?'warm':'green'))}${z?.Timed?`<p class="hint">原始双存批次 · ${z.Timed.Match?'TF 校验一致':'TF 未确认'} · ${esc(z.Timed.Folder)}</p>${btn('mirror','打开电脑博世文件','folder','link',z.ID)}`:''}${demo?`<div class="seg" aria-label="回放记录"><button data-act="example" aria-pressed="${state.field}" class="${state.field?'selected':''}">本次实板 · 5 轮</button><button data-act="history50" aria-pressed="${!state.field}" class="${state.field?'':'selected'}">历史 · 50 轮</button></div>
 <div class="spread"><span class="counter" id="position">${state.pointer} <small>/ ${state.example.length} 轮</small></span>${btn('play','从头播放','play','small')}</div><input id="scrub" type="range" aria-label="选择回放周期" value="${state.pointer}" min="1" max="${state.example.length}"><p class="hint">${state.field?'采集用时 68.55 秒。第 2 轮加热未稳定，已剔除。博世格式文件按缺口分成 1 轮和 4 轮。':'拖动查看各轮的十步气阻。'}回放仅供查看，不参与训练。</p>`:`<p>实物编号　${esc(z.Plan.Group||'—')}<br>有效周期　${z.Summary.Count} 轮<br>连续片段　${z.Summary.Runs.length} 段<br>剔除预热　${z.Plan.Trim} 轮</p><p class="hint">${esc(z.Plan.Note)}</p>${btn('diagnose','批次诊断','signal','primary wide',z.ID,!!live.Busy)}<div class="actions">${btn('archive','原始训练格式','load','small',z.ID)}${btn('openBatch','原文件','file','small',z.ID)}</div>`}</div><div class="card" id="quality">${qualityHTML()}</div></div>`
 }else if(live.Busy)box=`<div class="card control" id="progress">${progressHTML()}</div>`;
 return h+`<div class="layout"><div class="stack"><div class="card chartcard" id="plot">${chartHTML()}</div><div id="fingerprint" class="card" hidden></div>
 ${historic?`<div class="card" id="pointCard">${pointHTML()}</div>`:`<div class="card" id="env">${envHTML()}</div>${live.Busy||live.Rows?.length?`<div class="card" id="quality">${qualityHTML()}</div>`:''}`}</div>
 <div class="stack">${box}${!historic&&!live.Busy&&live.Problem?note(esc(live.Problem),'red'):''}${!historic&&!live.Busy&&live.Last&&byID(live.Last)?`<div class="card">${section('最近完成',btn('detail','查看批次','arrow','link',live.Last))}<p class="hint top8">${esc(live.Message)}</p>${byID(live.Last)?.Timed?btn('mirror','打开电脑博世文件','folder','link',live.Last):''}</div>`:''}</div></div>`
}
function pointHTML(){
 let r=activeData().at(-1);
 if(!r)return '';
 return section('十步测点',badge('序号 '+r.Seq))+`<div class="scroll top12"><table><thead><tr><th>步骤</th><th>温区</th><th>气阻</th><th>温度</th><th>相对湿度</th><th>气压</th></tr></thead><tbody>${r.P.map((p,i)=>`<tr><td>${i+1}</td><td>${profile[i][0]}°</td><td>${compact(p.Ohms)}</td><td>${num(p.CentiC/100,2)}°</td><td>${num(p.CentiRH/100,2)}%</td><td>${num(p.Pa/100,2)}</td></tr>`).join('')}</tbody></table></div>`
}
function libraryPage(){
 const items=samples.filter(r=>state.filter==='all'||r.Plan.Role===state.filter);
 const partial=v.Partials||[];
 return heading('样本库','原始数据、校验收据和标记保存在本机项目目录。',btn('records','打开目录','file')+btn('importJob','导入 TF 任务','file')+btn('import','导入 CSV','load','primary'))+`<div class="stack">
 ${partial.length?`<div class="card stack tight"><h2>中断的采集</h2>${partial.map(k=>`<div class="spread"><span class="mono">${esc(k)}</span>${btn('recover','复核并恢复完整批次','','small',k)}</div>`).join('')}</div>`:''}
 <div class="card flush"><div class="pad section"><h2>全部批次　<span class="tag">${items.length} / ${samples.length}</span></h2>
 <div class="seg">${Object.entries({all:'全部',...purposes}).map(([k,x])=>`<button data-act="filter" data-key="${k}" class="${k===state.filter?'selected':''}">${x}</button>`).join('')}</div></div>
 ${items.length?`<div class="scroll"><table><thead><tr><th>类别 / 实物编号</th><th>用途</th><th>入库时间</th><th>有效轮次</th><th>间断</th><th>操作</th></tr></thead><tbody>${items.map(r=>r.Issue?`<tr><td colspan="6" class="red">隔离 · ${esc(r.ID)}　${esc(r.Issue)}</td></tr>`:
 `<tr><td><b>${esc(purpose(r.Plan))}</b><div class="hint">${esc(r.Plan.Group||r.ID.slice(0,8))}</div></td><td>${badge(purposes[r.Plan.Role],r.Plan.Role==='train'?'green':r.Plan.Role==='test'?'warm':'')}</td><td>${tagTime(r.Created)}<div class="hint">${r.JobBatch?'J'+r.Summary.Session.toString(16).padStart(7,'0').toUpperCase()+' · B'+String(r.JobBatch).padStart(3,'0'):esc(r.Origin)}</div></td><td>${r.Summary.Count} 轮</td><td>${r.Summary.Runs.length-1} 处</td><td><div class="actions">${btn('detail','查看','','link',r.ID)}${btn('diagnose','诊断','','link',r.ID,!!live.Busy)}${r.Plan.Role==='unmarked'?btn('annotate','标记','','link',r.ID):''}${btn('archive','导出','','link',r.ID)}</div></td></tr>`).join('')}</tbody></table></div>`:empty('archive','这里还没有样本','采集一个新批次，或导入已有的 13 列 HP-354 CSV。',btn('view','前往采集','signal','primary',0))}
 <div class="footnote">同一实物请沿用相同编号，首次指定训练或验证用途后锁定。未标记批次不会进入训练。</div></div>
 <div class="card">${section('当前项目目录',btn('open','打开项目','file','link','project'))}<p class="path top8">${esc(home.Root)}</p></div></div>`
}

function task(no,name,description,action=''){
 return `<div class="task"><span class="nr">${no}</span><div><h3>${name}</h3><p>${description}</p>${action?`<div class="actions top12">${action}</div>`:''}</div></div>`
}
function distribution(){
 if(!labels.length)return empty('layers','先定义你的气味类别','设置 2–4 类，建议保留日常背景空气。未标记的原始指纹可在样本库手动标记。',btn('settings','设置类别','plus','primary'));
 const max=Math.max(...v.Training,...v.Testing,50);
 return `<div class="stack top16">${labels.map((name,i)=>`<div><div class="spread"><b>${esc(name)}　${i===project.Background?badge('背景'):''}</b><span class="hint">训练 ${v.Training[i]} 轮 / ${v.GroupsTrain[i]} 件　·　验证 ${v.Testing[i]} 轮 / ${v.GroupsTest[i]} 件</span></div>
 <div class="bar top8"><b style="width:${100*v.Training[i]/max}%"></b></div><div class="bar alt top8"><b style="width:${100*v.Testing[i]/max}%"></b></div></div>`).join('')}</div><div class="plotfoot"><span><i class="swatch"></i>训练轮次　<i class="swatch" style="background:#c04816"></i>独立验证轮次</span>已扣预热</div>`
}
function conditionHTML(){
 if(!v.Conditions?.some(c=>c.Batches))return '';
 const range=(a,b)=>a===b?num(a,2):num(a,2)+'–'+num(b,2);
 return `<details class="top16"><summary>对照训练条件</summary><div class="scroll top12"><table>
 <thead><tr><th>类别</th><th>实物 / 批次</th><th>温度 ℃</th><th>湿度 %</th><th>最长连续</th></tr></thead>
 <tbody>${v.Conditions.map(c=>`<tr><td>${esc(c.Label)}</td><td>${c.Groups} / ${c.Batches}</td><td>${c.Groups?range(c.MinC,c.MaxC):'—'}</td><td>${c.Groups?range(c.MinRH,c.MaxRH):'—'}</td><td>${c.Longest} 轮</td></tr>`).join('')}</tbody></table></div>
 <p class="hint top8">取裁剪后第 1 步的批内中位数，同一实物多批再取中位数。表中列出各实物的范围。温湿度差异可能让模型学到采集环境。</p></details>`;
}
function trainPage(){
 const ex=home.Exports||[],tips=[...(v.Alerts||[]),...(v.Warning||[])],ok=v.Ready&&v.GroupsTrain.every(n=>n>=2);
 const left=`<div class="stack">
 <div class="card">${section('样本分布',btn('view','管理样本','archive','link',1))}${distribution()}${conditionHTML()}${groupShapeEntry()}
 ${tips.length&&labels.length?`<div class="top16">${note(tips.map(esc).join('<br>'),'warm')}</div>`:''}</div>
 <div class="card stack">${section('博世 AI-Studio',badge('Desktop 3.2.1'))}
 <div class="tasks">${task('1','导出训练快照','只含训练组。按连续片段导出会在缺轮处拆分，适合时间窗口。按批次导出每批一对文件，保留原时间和缺口，适合逐轮训练。',btn('exportSessions','按批次导出','load','primary','',!v.Ready)+btn('export','按连续片段导出','load','','',!v.Ready)+btn('open','历史导出','file','link','exports'))}
 ${task('2','在博世软件中训练','新建 BME690 项目，导入 Raw 下的 .bmerawdata。按对应表分组，确认单传感器、HP-354 和连续 1/0。选择 Classification。',btn('launch','打开 AI-Studio','arrow','small','',!home.Tools.AI)+btn('ai','指定程序','','link'))}
 ${task('3','导回分类模型','在 Training Results 选择 Export for BSEC 3.3.0.1，解压后导入 .config 文件。逐项核对输出通道顺序。',btn('bosch','导入博世配置','up','small','',!ex.length||!home.Tools.DLL)+btn('dll','选择 BSEC 库','','link'))}
 </div></div></div>`;
 return heading('训练模型','按实物分组，保留独立的验证样本。',btn('manual','查看实验指南','book'))+
 `<div class="columns">${left}<div class="stack">
 <div class="card stack tight">${section('本机训练',badge('ICL1','green'))}
 <p>使用十步气阻的相对变化训练分类器。每类至少需要两件独立训练样本。时钟、温度和湿度不作为预测输入。</p>
 <div class="hint">训练只在电脑上执行，自动保存输入快照。此模型使用山岚格式，需要 3.0.6 或更新固件。</div>
 ${btn('fit','训练本机模型','network','primary wide','',!ok)}
 ${!ok?'<p class="hint">满足训练条件后启用。</p>':''}</div>
 <div class="card stack tight">${section('训练快照',badge(ex.length+' 份'))}
 ${ex.length?ex.slice(0,6).map(x=>`<div class="faint stack compact"><div class="spread"><b>${tagTime(x.Created)}</b><span class="tag">${esc(x.ID.slice(0,6))}</span></div><div class="hint">${x.Layout==='session'?'按批次':'按连续片段'}　${x.Batches.length} 批　共 ${x.Counts.reduce((a,b)=>a+b,0)} 轮</div><div class="actions">${btn('trainingFolder','对应表与清单','file','link',x.ID)}${btn('rawFolder','Raw 目录','','link',x.ID)+btn('specimens','核对博世样本','shield','link',x.ID)}</div></div>`).join(''):'<p class="hint">还没有导出。快照会保留当时的标签、预热裁剪和原始数据校验值。</p>'}</div>
 <div class="card stack tight"><h3>本机工具</h3>${['AI','DLL'].map((z,i)=>`<div><div class="spread"><small>${i?'BSEC 3.3.0.1':'AI-Studio 3.2.1'}</small>${btn(z.toLowerCase(),home.Tools[z]?'重新选择':'选择','','link')}</div><div class="path">${esc(home.Tools[z]||'尚未指定')}</div></div>`).join('')}</div>
 </div></div>`
}
const modelPicker=()=>`<select aria-label="选择模型" id="model">${models.map(m=>opt(m.Key,(m.Kind==='ICL1'?'本机':'博世')+' · '+m.ModelID+' · '+tagTime(m.Created),state.model)).join('')}</select>`;
const noModel=()=>`<div class="card">${empty('network','当前项目还没有模型','可以导入本项目训练好的博世配置，也可以使用本机分类器。',btn('view','前往训练','arrow','primary',2))}</div>`;
function studyPlanCard(m,z){
 const rows=v.Study||[],target=m?.Target||project.Target||90;
 if(rows.length<3)return '';
 const perfect=Math.ceil(3.841458820694124*target/(100-target));
 const many=rows.reduce((x,a)=>x+a.Groups,0);
 const full=rows.filter(a=>a.Groups>=perfect).length;
 const ideal=rows.length*perfect;
 const under=rows.filter(a=>a.Groups>0&&a.Days<2).map(a=>esc(a.Label));
 const row=q=>`<tr><td>${esc(q.Label)}${q.Unknown?' · 类外':''}</td><td><b>${q.Groups}</b> 件</td><td>${q.USB}</td><td>${q.Days}</td><td>${q.Aliases}</td><td>${q.Short}</td><td>${q.Repeats}</td></tr>`;
 return `<details id="samplePlan" class="card study" ${!m||!z?'open':''}><summary>验证采样计划<span>${many} 件入库　·　${full} / ${rows.length} 组达到理想样本量</span></summary>
 <div class="stack tight top16">
 <div class="faint"><b>${target}% 目标　·　理想情况下每组至少 ${perfect} 件</b><p class="hint top8">${labels.length} 个已知类别和一组外部干扰共 ${ideal} 件。按双侧 95% Wilson 区间、每件都判对、干扰全部拒识计算。误判和未确认会影响结果。建议事先确定样本量，固定模型后一次评估。</p></div>
 <div class="scroll"><table><thead><tr><th>用途 / 真实类</th><th>实物</th><th>USB 实物</th><th>采集日</th><th>设备</th><th>不连续</th><th>重复批次</th></tr></thead>
 <tbody>${rows.map(row).join('')}</tbody></table></div>
 ${under.length?note('请留意日期影响。'+under.join('、')+' 的实物记录覆盖不到两个可核对的 USB 采集日。建议让各类在相似条件下交替采集。','warm'):''}
 <div class="hint">按实物编号统计入库首批，含其他模型用过的样本。正式验证另行筛选。采集日按本机时区统计原始 USB 收据。设备按板号与传感器代号计数。不连续指首批前五轮里找不到连续两轮，包含仅有一轮的实物。外部干扰单独统计。</div>
 </div></details>`
}
function verdict(z){
 if(z?.Eligible&&z.Comparison)return badge('按模型原目标通过','warm')
 return z?.Eligible?badge('达到模型目标','green'):z?badge('证据不足或未达标','warm'):badge('未验证')
}
function checkPage(){
 const m=currentModel(),z=state.check,a=z?.Stats;
 const h=heading('独立验证','每件独立实物只计一次，未确认也计入分母。',btn('open','验证记录','file','','checks'));
 if(!m)return h+'<div class="stack">'+noModel()+studyPlanCard(null,null)+'</div>';
 const rows=z?.Evidence||[];
 const one=`<div class="card"><div class="spread wrap">${section('选择模型',verdict(z))}<div class="actions">${btn('score','运行独立验证','test','primary','',!v.GroupsTest.some(a=>a>0)&&!samples.some(r=>r.Plan.Role==='unknown'))}${btn('report','导出报告','load','','',!z)}</div></div>
 <div class="top16">${modelPicker()}</div><div class="hint top12">通道顺序　${m.Channels.map(esc).join(' → ')}　 /　每类精确率与召回率 95% 下限目标 ≥ ${m.Target}%</div>${z?.Comparison?note(esc(z.Comparison),'warm'):(m.Target!==project.Target?note('创建时目标 '+m.Target+'%。当前项目设置为 '+project.Target+'%，只影响后续模型。'):'')}</div>`;
 const details= !z?`<div class="card">${empty('shield','尚未验证此模型','选取未参加训练的实物采集“独立验证”批次。可以另采“外部干扰”，检查未知气味是否被错误接收。',btn('view','前往采集','signal','',0))}</div>`:
 `<div class="card stack">${section('验证结果',`<small>${tagTime(z.Checked)}</small>`)}
 <div class="metricgrid">${metric('正确 / 已知样本',a.Correct+' / '+a.Total)}${metric('准确率',a.Total?pct(a.Accuracy):'—')}${metric('宏平均 F1',a.Total?num(a.MacroF1,3):'—')}${metric('未确认',a.Abstain,'件')}</div>
 <div class="hint">准确率 95% Wilson 区间　${a.Total?pct(a.Lower)+' – '+pct(a.Upper):'—'}　·　已知类确认率 ${a.Total?pct(a.Coverage):'—'}　·　外部干扰误接收 ${a.Unknown?a.FalseAccept+' / '+a.Unknown+'，风险 95% 上限 '+pct(a.UnknownUpper):'未测'}</div>
 ${z.Notes?.length?note(z.Notes.map(esc).join('<br>'),'warm'):''}
 <div class="scroll"><table><thead><tr><th>类别</th><th>正确 / 实物数</th><th>精确率</th><th>精确率下限</th><th>召回率</th><th>召回率下限</th><th>F1</th></tr></thead><tbody>
 ${a.Classes.map(c=>`<tr><td>${esc(c.Label)}</td><td>${c.Correct} / ${c.N}</td><td>${c.Called?pct(c.Precision):'—'}</td><td>${c.Called&&Number.isFinite(c.PrecisionLower)?pct(c.PrecisionLower):'—'}</td><td>${c.N?pct(c.Recall):'—'}</td><td>${c.N?pct(c.Lower):'—'}</td><td>${c.N?num(c.F1,3):'—'}</td></tr>`).join('')}</tbody></table></div>
 </div><div class="card stack tight"><h2>混淆矩阵</h2><div class="hint">行是真实类别，列是模型结果，单位为件。</div><div class="scroll"><table><thead><tr><th>实际 / 预测</th>${labels.map(s=>`<th>${esc(s)}</th>`).join('')}<th>未确认</th></tr></thead><tbody>${a.Matrix.map((row,i)=>`<tr><td>${esc(labels[i])}</td>${row.map((n,j)=>`<td class="${i===j?'green bold':n?'warm':''}">${n}</td>`).join('')}</tr>`).join('')}</tbody></table></div>
 <small>略过重复实物 ${z.Repeats} 件，已用于其他模型的样本 ${z.Reused} 件，隔离异常 ${z.Skipped} 件。</small>
 <details><summary>查看每件样本的决策</summary><div class="scroll"><table><thead><tr><th>实物编号</th><th>真实类别</th><th>预测类别</th><th>判定依据</th></tr></thead><tbody>${rows.map(r=>`<tr><td>${esc(byID(r.ID)?.Plan.Group||r.ID.slice(0,8))}</td><td>${esc(labels[r.Truth]||'外部干扰')}</td><td>${esc(labels[r.Guess]||'未确认')}</td><td>${esc(r.Reason)}</td></tr>`).join('')}</tbody></table></div></details></div>`;
 return h+`<div class="stack">${one}${details}${studyPlanCard(m,z)}<div class="card stack tight"><h3>如何判定</h3><p class="hint">普通模型取每件实物首批的前 5 轮，按设备计时估算 90 秒限时（3542FB99 启用新版 138 秒窗口），连续 2 轮同类才确认。遇缺口，本地模型清空连续计数，博世模型仅采用起始连续段。已用于其他模型的验证样本不能反复调参后再用。已知样本中每类精确率和召回率的 95% 区间下限要达到本模型的目标，还要检查跨日、背景类、外部干扰和训练覆盖。单次成绩不能保证换房间或换传感器后的效果。</p></div></div>`
}
function scoreHistory(){
 const a=live.Air||{}, t=live.Trace;
 if(!live.Connected||!t||!['E36D2E1A','3542FB99'].includes(t.LoadedID)||!t.Ticket||t.Ticket!==a.Ticket||a.Goal||a.Reference||
    ![1,2,8,9].includes(a.State)||!Number.isInteger(a.Complete)||a.Complete<1||a.Complete>(t.Conditioned?16:5)||
    !Array.isArray(t.Cycles)||t.Complete>a.Complete)return '';
 const seen=new Set();
 const rows=Array.from({length:a.Complete},(_,i)=>{
  const v=t.Cycles[i];
  if(!v?.Have||![v.Air,v.Aroma].every(n=>Number.isInteger(n)&&n>=0&&n<=1000)||Math.abs(v.Air+v.Aroma-1000)>5)
   return '<tr><th>'+(i+1)+'</th><td colspan="3">未读到本轮分数</td></tr>';
  const label=v.Gate===1?'预热':v.Air>=750?'空气':v.Aroma>=750?'香薰':'未过线';
  if(label!=='未过线'&&label!=='预热')seen.add(label);
  return '<tr><th>'+(i+1)+'</th><td>'+(v.Air/10).toFixed(1)+'%</td><td>'+(v.Aroma/10).toFixed(1)+'%</td><td>'+label+(v.Gate===2?' · 重新计票':'')+'</td></tr>'
 }).join('');
 let hint=seen.size>1?'本次出现过相反的高分，建议复核现场。':'首轮可能受加热切换影响。';
 if(t.Conditioned)hint=(seen.size>1?'本次出现过相反的高分。':'')+'前 6 个物理周期用于预热。气阻变化过大时重新计票。表中只列完整轮次。';
 const tries=t.Retries>0?' · 重读 '+Number(t.Retries)+' 次':'';
 return '<section class="scoreSheet"><div class="spread"><b>逐轮模型分数</b><small>编号 '+Number(t.Ticket)+tries+'</small></div>'+
 '<table aria-label="空气和香薰逐轮模型分数"><thead><tr><th>轮</th><th>空气</th><th>香薰</th><th>过线</th></tr></thead><tbody>'+rows+
 '</tbody></table><p class="hint '+(seen.size>1?'warm':'')+'">'+hint+'满 75% 且状态合格才投票，连续两票同类才确认。分数不代表准确率。</p></section>'
}
function renderBoard(){
 if(!$('deviceStatus'))return;
 let r=live.Air||{},x=live.Extra||{};
 const result=live.Connected&&r.State===2?r.Name:'';
 const matched=result&&!r.Reference&&!r.Goal&&x.Origin&&x.LoadedID==='3542FB99'&&x.Ticket===r.Ticket&&x.ScanState===2;
 const review=matched&&live.Trace?.Ticket===r.Ticket&&live.Trace.LoadedID===x.LoadedID&&live.Trace.Origin===x.Origin&&live.Trace.Complete===r.Complete?live.Trace.Review:'';
 const usb=document.querySelector('[data-act="upload"]');
 if(usb)usb.disabled=live.Busy||!live.Connected||!x.Available||!x.Card||!r.Ready||$('target')?.value!=='new';
 $('deviceStatus').innerHTML=`<div class="card stack tight">${section('实板识别',badge(live.Connected?live.Port:'未连接',live.Connected?'green':''))}
 ${live.Connected?`<div class="hint">${esc(x.Version||'兼容协议')}　·　${x.Available?x.Card?'已检测到 TF 卡':'未检测到 TF 卡':'TF 读卡器模式'}</div>`:''}
 ${live.Busy&&live.Mode==='scan'&&['3.0.13','4.0.0','4.0.1','4.0.2','4.0.3','4.0.4','4.0.5','4.0.6'].includes(x.Version)?note('长时采集模型 3542FB99 会先预热，最长 138 秒。请保持环境不变。','warm'):''}
 ${live.Busy?progressHTML():`<div class="faint"><b>${live.Connected?esc((matched?("待复核 · 板端输出 "+result):result)||r.StateText||'尚未识别'):'等待连接卡片'}</b><p class="hint top8">${result?esc(r.Reference?'博世参考通道，非自训结果':'实板输出 · 通道 '+(r.Channel+1)):'短时暂停空气监测，使用卡片当前模型。'}</p></div>${btn('scan','运行一次板上识别','signal','wide','',!live.Connected||!r.Ready)}`}
 ${live.Connected&&x.Origin&&x.LoadedID&&x.Ticket===r.Ticket&&x.ScanState===r.State&&!r.Reference?`<div class="faint"><small>本次识别使用</small><h3 class="top8">${esc(x.Origin)}　<span class="mono">${esc(x.LoadedID)}</span></h3>${x.Attempts===2?note('TF 首次读取失败，第二次读取成功','warm'):''}${x.SourceNote?`<p class="hint top8">${esc(x.SourceNote)}</p>`:''}${x.ScanSummary?`<p class="hint top8">${esc(x.ScanSummary)}</p>`:''}</div>`:''}
 ${matched?note('试验模型曾把普通空气判为香薰，满分也可能误判。'+(review?' '+esc(review):''),'warm'):''}
 ${scoreHistory()}
 ${live.Connected&&x.ModelID?`<small>最近核实的 TF 模型　${esc(x.ModelID)}</small>`:''}
 ${live.Connected&&x.SlotNote&&live.Problem!==x.SlotNote?note(esc(x.SlotNote),'warm'):''}
 ${live.Problem?note(esc(live.Problem),'red'):''}</div>`
}
function devicePage(){
 const m=currentModel(),z=state.check,ic=m?.Kind==='ICL1';
 const h=heading('写入设备','USB 写入只更新 TF 模型文件。右侧可核对本次识别实际使用的模型。',btn('view','返回验证','back','',3));
 const core=!m?noModel():`<div class="card stack">
 ${section('部署模型',verdict(z))}${modelPicker()}${z?.Comparison?note(esc(z.Comparison),'warm'):''}
 <div class="duo"><div><small>模型格式</small><h3>${ic?'山岚 · ICL1':'博世 · ICM3'}</h3></div><div><small>包大小 / CRC32</small><h3 class="mono">${m.Bytes} B · ${esc(m.ModelID)}</h3></div></div>
 <div class="chiprow">${m.Channels.map((c,i)=>badge((i+1)+'　'+c)).join('')}</div>
 ${field('卡片版本',`<select id="target"><option value="new">3.0.6 及以上　·　GASMODEL.BIN</option>${ic?'':`<option value="legacy" ${live.Connected&&!live.Extra.Available?'selected':''}>3.0.5　·　BOSCH.BIN</option>`}</select>`)}
 ${!z?.Eligible?`<div>${note('此模型没有达到独立验证目标。工程试用仅供检查传输和识别链路。','warm')}<label class="check top12"><input id="trial" type="checkbox"><span>我知道当前证据不足，仅作工程试用。</span></label></div>`:''}
 <div class="actions">${btn('upload','USB 写入','plug','primary','',!live.Connected||!live.Extra.Available||!live.Extra.Card||!live.Air.Ready)}${btn('drive','写入读卡器','sd')}${btn('modelFile','另存模型','load')}</div>
 <div class="hint">USB 写入必须使用支持该功能的固件，在空气主页空闲时进行。手动写卡请先将设备断电，并在电脑安全弹出后装回。</div>
 </div>`;
 return h+`<div class="layout"><div class="stack">${core}
 <div class="card stack tight"><h3>在卡片上使用</h3><p class="hint">将文件放在 TF 卡根目录，进入「功能 → 气体识别 → 十步识别」。新版优先读取 GASMODEL.BIN，保留原有 BOSCH.BIN 作为兼容路径。3.0.13 会重读一次，读卡或校验仍失败时停止。无卡或无模型时可用内置试验模型。专用硫类扫描仍使用原厂参考配置。</p><p class="hint">请用未参与训练的实物现场复测。模型类别只在相应实验条件下有意义，不能用于气体泄漏或人身安全判断。</p></div></div>
 <div id="deviceStatus"></div></div>`
}
