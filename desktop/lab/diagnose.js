"use strict";
function groupShapeEntry(){
 const checks=v.Patterns||[]
 if(!checks.length)return ''
 const x=checks.reduce((a,b)=>a.Reversed>=b.Reversed?a:b)
 const headline=x.GroupsA<2||x.GroupsB<2?'实物数偏少':x.Reversed?x.Reversed+' / 10 步有反转':'对照训练条件'
 return `<div class="shapeEntry top16"><div><b>跨实物对照</b><p class="hint">${esc(x.A)} 与 ${esc(x.B)}　·　${headline}</p></div>${btn('inspectTraining','查看十步','signal','small')}</div>`
}
function showTrainingShape(){
 const checks=v.Patterns||[]
 if(!checks.length)return
 const range=(a,b)=>a===b?num(a/1e6,4):num(a/1e6,4)+' – '+num(b/1e6,4)
 const signed=a=>(a>0?'+':'')+num(a,2)+'%'
 const info=checks.map((q,i)=>{
  const count=q.GroupsA>=2&&q.GroupsB>=2
  const start=q.FirstA===0&&q.FirstB===q.BatchesB||q.FirstB===0&&q.FirstA===q.BatchesA
  const message=!count?'至少一类只有一个实物。单条件下分得开，换样品后仍可能不同。':
     q.Reversed?'相同加热步骤下，换一对实物，气阻变化就可能从升高变成降低。对照采样距离、温湿度与上次扫描后的等待时间。':
       '目前没有观察到方向反转。仍需用另一批实物独立验证。'
  return `<details class="dTrace shapeGroup" ${i===0?'open':''}><summary>${esc(q.A)} 与 ${esc(q.B)}　·　${q.Reversed} / 10 步有反转</summary>
  <p class="top12">${message}</p>
  <div class="shapePair">${['A','B'].map(k=>`<div><b>${esc(q[k])}</b>　${q['Groups'+k]} 件实物<p class="hint">${q['First'+k]} / ${q['Batches'+k]} 批保留设备第 1 轮</p></div>`).join('')}</div>
  ${start?note('两类的起点完全不同。模型可能把升温过程当成气味，建议统一每次采集的起始条件。','warm'):''}
  <div class="scroll top12" tabindex="0"><table><thead><tr><th>步骤</th><th>温区</th><th>${esc(q.A)} / MΩ</th><th>${esc(q.B)} / MΩ</th><th>变化范围</th><th>方向</th></tr></thead>
  <tbody>${q.Steps.map(s=>`<tr><td>${String(s.Step).padStart(2,'0')}</td><td>${s.C} °C</td><td>${range(s.MinA,s.MaxA)}</td><td>${range(s.MinB,s.MaxB)}</td><td>${signed(s.Low)} 至 ${signed(s.High)}</td><td>${s.Flip?badge('有反转','warm'):s.Overlaps?'有相同值':s.Low>0?'升高':'降低'}</td></tr>`).join('')}</tbody></table></div>
  <p class="hint top8">每个步骤先取剔除预热后的批中位数，同一实物做过多批再取中位数。表中范围来自所有跨类实物组合，变化按第二类相对第一类计算。微小变化也可能反转。</p></details>`
 }).join('')
 modal('训练前检查 · 十步气阻',`<div class="stack compact"><p>这里只看训练数据，不读取独立验证的分数。反转说明用该步的单一阈值难以稳定区分两类。其他步骤组合仍可能有用。</p>${info}${note('本页只提供检查建议，不删除周期，不改变训练文件或模型。')}</div>`,'',true)
}
// These prompts describe acquisition context only. Stability never disables start.
function preflightHTML(){
 if(!live?.Connected||live.Busy||!live.Air?.Ready)return '';
 const a=live.Air;
 const age=Date.now()-new Date(live.Updated).getTime();
 const recent=!!live.HasAir&&Number.isFinite(age)&&age>=-2000&&age<16000&&a.Fresh;
 const ok=recent&&a.Valid&&a.Stable&&a.RunIn&&a.Grade>0&&a.Grade<=3;
 const name=ok?'空气算法已恢复':!recent?'采前状态待更新':'空气算法还在恢复';
 const msg=ok?'请让每一类都从相近的背景条件开始。':!recent?'确认窗口可以刷新当前状态。':'建议等空气读数恢复再测。立即采集也会保留当时状态。';
 return `<div class="baseline ${ok?'ready':''}"><b>${name}</b><span>${msg}</span></div>`
}
function updatePreflight(){
 for(const id of ['preScan','preScanModal']){
  const e=$(id);
  if(!e)continue;
  const html=preflightHTML();
  if(html!==e.innerHTML)e.innerHTML=html;
  e.hidden=!html
 }
}
function preflightRecord(z){
 if(z.Before){
  const b=z.Before;
  return note(`采前状态已存入收据。${z.PreReady?'空气算法已恢复':'空气算法未确认恢复'}，精度等级 ${esc(b.Grade)}，状态序号 ${esc(b.Serial)}。${b.Fresh&&b.Valid?'温度 '+num(b.Temperature,2)+' °C，湿度 '+num(b.RH,2)+' %。':''}${z.PreReady?'':'请核对不同气味的等待时间是否相近。'}`,z.PreReady?'':'warm')
 }
 if(z.Known){
  const h=z.Known;
  const begin=h.Previous===null?'':`距上一档案批结束 ${num(h.Previous,1)} 秒。`;
  return note(`已按文件摘要匹配历史日志 ${esc(h.Batch)}。${begin}采前 ${num(h.Delay,2)} 秒的 IAQ ${h.Valid?'已可用':'尚未恢复'}，最后一分钟有 ${esc(h.Count1)} 条合格读数。仅供比较采前条件。`,h.Valid?'':'warm')
 }
 return note('此批没有采前状态记录。旧收据仍可正常使用。')
}
function comparisonDetail(b,i){
 const t=b.Timing;
 return `<details class="dTrace" ${i===0?'open':''}><summary>${esc(b.Name)} · ${esc(b.ID)}</summary>
 <p class="top8">${esc(t.Explanation)} 限时内 ${t.Cut} 轮，达标 ${t.Passed} 轮。</p>
 <p class="hint">${esc(t.Advice)}</p>
 <div class="scroll top12 diagTable" tabindex="0"><table><thead><tr><th>有效轮</th><th>设备序号</th><th>约 / 秒</th><th>空气</th><th>香薰</th><th>计票</th><th>断点</th></tr></thead>
 <tbody>${b.Rows.map(row=>`<tr class="${row.Chosen?'dWin':row.Stage==='仅观察'?'dLate':''}"><td>${row.Index}</td><td>${row.Seq}</td><td>${esc(row.Elapsed)}</td><td>${num(row.Score[0]/10,1)}%</td><td>${num(row.Score[1]/10,1)}%</td><td>${esc(row.Stage)}</td><td>${esc(row.Reset||'—')}</td></tr>`).join('')}</tbody></table></div></details>`
}
function diagnosisHTML(z){
 const q=z.Audit, models=z.Models||[];
 const uncertain=z.StartSeq>1||z.FirstGap>0&&z.FirstGap<=5;
 const scores=models.length?`<div class="stack tight">
 ${section('原规则与延长观察',badge('试验结果','warm'))}
 <p class="hint">${esc(z.Notice)}</p>
 <div class="scroll"><table class="diagComparison"><thead><tr><th>配置</th><th>卡片规则回放</th><th>延长观察试算</th></tr></thead><tbody>
 ${models.map(b=>`<tr><td>${esc(b.Name)}<br><small>${esc(b.ID)}</small></td><td>${badge(b.Answer,b.OK?'green':'warm')}<br><small>${esc(b.When)}</small></td><td>${esc(b.Timing.Extension)}${b.Timing.Conflict?'<br>'+badge('有反向证据','warm'):''}</td></tr>`).join('')}</tbody></table></div>
 <p class="hint">原规则在前 5 个有效周期、90 秒内要求相邻两轮同类且各至少 75%。延长试算上限为 20 轮或 360 秒，最近 5 个有效周期至少有 3 票同类，最后 2 票必须连续。两者都用同一批原始观测。分数未校准为正确概率。</p>
 ${uncertain?note('开头有缺轮。回放按物理序号估时，断点重置连票。正式独立验证对博世模型只计从首轮开始的第一段连续记录，结论可能更保守。','warm'):''}
 ${models.map(comparisonDetail).join('')}
 </div>`:'';
 return `<div class="stack diagContent">
 ${preflightRecord(z)}
 <div>${section('完整性与变化',badge(q.Flags,'warm'))}
 <p class="top8">首个有效物理轮为 ${z.StartSeq}，共 ${q.Segments} 段，最长连续 ${q.Longest} 轮。</p>
 <p class="hint">${esc(q.Drifting)}。${esc(q.Note||'')}复核标记不参与训练或自动删样。</p>
 <details class="dTrace"><summary>查看十步气阻和复核标记</summary>
 <div class="scroll top8"><table><thead><tr><th>步骤</th><th>目标温度</th><th>中位数 / MΩ</th><th>相对偏差</th><th>首尾变化</th></tr></thead><tbody>
 ${q.Steps.map(x=>`<tr><td>${x.Step}</td><td>${x.Heat} °C</td><td>${esc(x.Median)}</td><td>${esc(x.Variation)}</td><td>${esc(x.Drift)}</td></tr>`).join('')}</tbody></table></div>
 <p class="hint top8">相对偏差按同一步骤的中位绝对偏差除以中位数计算。每端最多取 5 轮比较。至少 10 轮时，用修正 Z 分数的绝对值大于 3.5 标记整体幅度和相对形状变化。启动和真实气味变化都可能触发。</p>
 ${(q.Events||[]).map(x=>`<p class="top8">有效第 ${x.Index} 轮　·　设备第 ${x.Seq} 轮　·　${esc(x.Names)}</p>`).join('')}</details></div>
 ${z.Blocked?note(esc(z.Blocked),'warm'):''}${scores}
 <p class="hint dHash">原始 CSV　SHA-256　${esc(z.Hash)}</p></div>`
}
async function openDiagnosis(k){
 const r=await call('diagnose',{ID:k});
 modal('批次诊断',diagnosisHTML(r),'',true)
}
