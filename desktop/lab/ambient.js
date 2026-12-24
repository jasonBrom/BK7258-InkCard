"use strict";
// The history buffer belongs to this open desktop session. Split traces on
// disconnect, clock reversal, serial restart and paused or missing samples.
const airDesk={points:[], key:'iaq', span:15, last:null, phase:'', expired:false};
const airColumns={
 iaq:{label:'室内气体指数',unit:'IAQ',digits:1,step:10,second:'panel',detail:'相对指数随环境基线变化。它不代表颗粒物 AQI，数值高低不能单独判断具体污染物。'},
 t:{label:'温度',unit:'°C',digits:2,step:.6,detail:'BSEC 热补偿后经卡片平滑的温度。充电、手持和外壳通风都会影响读数。'},
 h:{label:'相对湿度',unit:'% RH',digits:1,step:2,detail:'与温度成对显示。热补偿也会影响湿度，建议先校准温度，再对照湿度。'},
 voc:{label:'TVOC 等效',unit:'ppb',digits:0,step:100,second:'pvoc',detail:'博世 3.3.0.1 的实验室验证范围为 50 至 1,200 ppb。范围外保留原值，仅供参考。'},
 eco:{label:'eCO₂ 估算',unit:'ppm',digits:0,step:100,detail:'由气体响应推算，可能受香薰和清洁剂影响。测量实际 CO₂ 需要独立的 CO₂ 传感器。'},
 p:{label:'气压',unit:'hPa',digits:1,step:1,detail:'卡片所在位置的气压，未折算到海平面。'}
};
const airClock=t=>new Date(t).toLocaleTimeString('zh-CN',{hour12:false});
const airFinite=x=>typeof x==='number'&&Number.isFinite(x);
function readAmbient(l,now=Date.now()){
 const a=l.Air||{},x=l.Extra||{}, v=x.Ambient, stamp=Date.parse(l.Updated);
 const blank={stamp,seq:0};
 if(!l.Connected)return {...blank,stage:'未连接',explain:'请连接卡片，开始读取环境数据。'};
 if(l.Busy&&l.Mode==='upload')return {...blank,stage:'正在传输',explain:'USB 正在传输模型，完成后继续查询。'};
 if(l.Busy||a.State===1)return {...blank,stage:'扫描中',explain:'传感器正在采集指纹，空气监测暂时停止。'};
 if(!l.HasAir||!Number.isFinite(stamp)||now-stamp>8500||stamp>now+2000)return {...blank,stage:'等待更新',explain:'没有近期读数，等待卡片返回新样本。'};
 if(!a.Fresh||!a.Serial)return {...blank,stage:'暂无新样本',explain:'扫描结束后先散热。没有实时样本时，下方曲线留空。'};
 const matched=x.Serial===a.Serial&&x.Ticket===a.Ticket;
 const source=x.AmbientLayout;
 if(source&&(!matched||!v?.Fresh||v.Published!==a.MS))return {...blank,stage:'等待同步',explain:'读数与屏幕状态来自不同采样周期，等待下一组。'};
 const climate=source?v.Pair:a.Valid;
 const gas=source?v.Gas:a.Stable&&a.RunIn&&a.Grade>0&&a.Grade<=3&&a.IAQ10>=0&&a.IAQ10<=5000;
 const voc=gas&&(source?v.TVOC:a.TVOC>=0&&a.TVOCGrade>0&&a.TVOCGrade<=3);
 const x0={stamp,seq:a.Serial,ms:a.MS,climate,gas,matched,grade:gas?a.Grade:null, outside:voc&&(a.TVOC<50||a.TVOC>1200),
   t:climate?a.Temperature:null,h:climate?a.RH:null,p:climate?a.Pa/100:null,
   iaq:gas?a.IAQ10/10:null,panel:source&&gas?v.Panel10/10:null,
   voc:voc?a.TVOC:null,pvoc:source&&voc?v.PanelPPB:null,
   eco:gas&&matched&&x.EValid?x.PPM:null,ohm:gas?a.Gas:null,power:source&&!!v?.Power,settling:source&&!!v?.Settling,
   restoring:source&&!!v?.Recovering,restored:a.Restored};
 if(x0.restoring){
  x0.stage=climate?'温湿度已恢复':'散热恢复中';
  x0.explain=climate?'正在复测气阻。卡片上标有「扫描前」的气体值不计入新采样。':'等待热影响减弱。扫描前读数只保留在墨水屏。';
 }else if(!gas){
  x0.stage=climate?'气体校准中':'等待稳定';
  x0.explain=climate?'温湿度已可用。IAQ、TVOC 和 eCO₂ 通过稳定性检查后分别显示。':'传感器正在稳定，指示值暂不采用。';
 }else if(x0.power){
  x0.stage='切换供电';x0.explain='温度补偿正在过渡，暂缓参考对照。';
 }else if(x0.settling){
  x0.stage='扫描后平滑';x0.explain='保留 BSEC 输出，墨水屏会平滑短时回落。';
 }else if(!climate){
  x0.stage='温湿度待更新';x0.explain='没有合格的温湿度组合，仅显示可用的气体读数。';
 }else{
  x0.stage='连续监测';x0.explain='约每 3 秒采样一次。校准等级描述算法状态，不能换算成准确率。';
 }
 return x0
}
function ambientObserve(l,at=Date.now()){
 const m=airDesk, a=readAmbient(l,at), last=m.last;
 if(!l.Connected){m.points=[];m.last=null;m.phase='';m.expired=false;return}
 if(!Number.isFinite(a.stamp))return;
 if(last&&(a.stamp<last.stamp||a.seq&&last.seq&&a.seq<last.seq&&last.seq-a.seq<2147483648)){
  m.points=[];m.last=null;m.phase='';
 }
 if(m.last&&((a.seq&&a.seq===m.last.seq&&a.ms===m.last.ms)||(!a.seq&&!m.last.seq))){
   if(a.seq && a.stamp-m.last.stamp>8500)m.expired=true;
   return
 }
 m.expired=false;m.last=a;m.points.push(a);
 let n=0;while(n<m.points.length-1&&m.points[n].stamp<a.stamp-21600000)n++;
 if(n)m.points.splice(0,n);
 if(m.points.length>7800)m.points.splice(0,m.points.length-7800);
}
function currentAmbient(now=Date.now()){
 const a=readAmbient(live,now),prev=airDesk.last;
 if(a.seq&&prev&&a.seq===prev.seq&&a.ms===prev.ms){
  if(airDesk.expired||now-prev.stamp>8500)return {seq:0,stage:'等待新序号',explain:'同一条样本已重复超过 8.5 秒，本次不显示实时值。'};
  a.stamp=prev.stamp;
 }
 return a
}

function airFmt(n,digits=1){return airFinite(n)?n.toFixed(digits):'—'}
function ambientValues(a){
 const active=airDesk.key;
 return Object.entries(airColumns).map(([id,v])=>{
  const primary=airFmt(a[id],v.digits);
  let detail=a.seq?'等待有效样本':'暂未更新';
  if(airFinite(a[id])){
   detail=id==='iaq'?'校准等级 '+a.grade+' / 3':id==='eco'?'气体响应推算':id==='p'?'本地气压':
          id==='voc'?a.outside?'超出实验室验证范围':'BSEC 等效值':a.power?'供电切换中':'已热补偿';
  }
  return `<button type="button" data-act="ambientMetric" data-key="${id}" class="amTile ${active===id?'selected':''}" aria-pressed="${active===id}">
    <span>${v.label}</span><strong>${primary}<small>${v.unit}</small></strong>
    <span class="amFoot ${id==='voc'&&a.outside?'amWarn':''}">${esc(detail)}</span></button>`
 }).join('')
}
function amStatus(a){
 const mood=!a.gas||a.settling||a.power?'waiting':'ok';
 return `<div class="amState ${mood}" data-seq="${a.seq||0}"><span class="amPulse"></span><b>${esc(a.stage)}</b><span>${esc(a.explain)}</span></div>
 <span class="mono">${a.seq?'#'+a.seq+'　'+airClock(a.stamp):'—'}</span>`
}
function amSource(a){
 const first=airFinite(a.iaq)?'算法输出 '+airFmt(a.iaq):'当前无合格 IAQ';
 const alt=airFinite(a.panel)?'显示用值 '+airFmt(a.panel):'显示用值 —';
 return `<div class="amDiag"><span>${esc(first)}</span><span>${esc(alt)}</span>
 <span>气阻 ${a.ohm?airFmt(a.ohm/1000,2)+' kΩ':'—'}</span>
 <span>${a.seq?a.restored?'已恢复学习状态':'本次启动学习中':'等待读取'}</span></div>`
}
function amTrend(){
 const d=airDesk,k=d.key,v=airColumns[k],p=d.points;
 const now=Date.now(),cutoff=now-d.span*60000;
 const pts=p.filter(a=>a.stamp>=cutoff&&a.stamp<=now+2000);
 const a=pts.filter(x=>airFinite(x[k]));
 const values=a.map(x=>x[k]), small=values.length?Math.min(...values):0, large=values.length?Math.max(...values):0;
 const dual=v.second&&pts.some(x=>airFinite(x[v.second]));
 const stats=values.length?`<span>最小 <b>${airFmt(small,v.digits)}</b></span>
  <span>最大 <b>${airFmt(large,v.digits)}</b></span>
  <span>中位数 <b>${airFmt(airMedian(values),v.digits)}</b></span>`:'';
 const cap=`<div class="amKey"><span>${dual?'BSEC 输出':v.label}</span>${dual?'<span>显示用值</span>':''}</div>`;
 const sub=`<div class="amTrendFoot"><span>${a.length} 个有效点</span>${stats}</div>`;
 if(!values.length)return `<div class="amNoData">${icon('breeze')}<b>等待${v.label}数据</b><span>缺失或未通过检查的读数不会按 0 绘制。</span></div>`+sub;
 if(dual)for(const x of pts)if(airFinite(x[v.second]))values.push(x[v.second]);
 const visible=dual?pts.filter(q=>airFinite(q[k])||airFinite(q[v.second])):a;
 const start=visible[0].stamp,end=visible[visible.length-1].stamp,single=start===end;
 const lo=Math.min(...values),hi=Math.max(...values),viewSpan=Math.max(v.step,(hi-lo)*1.25);
 let bottom=(lo+hi-viewSpan)/2;
 if(k!=='t')bottom=Math.max(0,bottom);
 const w=884,h=229,l=70,r=862,t=20,b=195;
 const X=n=>single?(l+r)/2:l+Math.min(1,Math.max(0,(n-start)/(end-start)))*(r-l),Y=n=>b-(b-t)*(n-bottom)/viewSpan;
 const grid=Array.from({length:5},(_,i)=>{
   const yy=t+i*(b-t)/4,stamp=start+i*(end-start)/4;
   const show=single?i===2:i===0||i===4||(visible.length>=3&&end-start>=2000&&i===2)||(visible.length>=5&&end-start>=4000);
   const label=airClock(stamp).slice(0,end-start<300000?8:5)
     +(!single&&end-start<1000?'.'+String(Math.round(stamp)%1000).padStart(3,'0'):'');
   return `<path d="M${l} ${yy}H${r}" stroke="#d6d9de" stroke-dasharray="3 4"/>
    <text x="${l-12}" y="${yy+4}" text-anchor="end">${airFmt(bottom+viewSpan*(4-i)/4,v.digits)}</text>
    ${show?`<text x="${X(stamp)}" y="220" text-anchor="${i===0?'start':i===4?'end':'middle'}">${label}</text>`:''}`
 }).join('');
 const shape=(key,color,dash)=>{
  let path='',prev=null,marks='',tail=null,markTail=false;
  const sparse=visible.length<=12;
  const dot=(xy,rad)=>`<circle cx="${xy.x}" cy="${xy.y}" r="${rad}" fill="${color}" stroke="#fff" stroke-width="1"/>`;
  for(const q of pts){
    if(!airFinite(q[key])){prev=null;continue}
    const connect=prev&&q.stamp>prev.stamp&&q.stamp-prev.stamp<=8500&&((q.ms-prev.ms)>>>0)<=8500&&((q.seq-prev.seq)>>>0)===1;
    const xy={x:X(q.stamp).toFixed(2),y:Y(q[key]).toFixed(2),stamp:q.stamp,ms:q.ms,seq:q.seq};
    path+=(connect?'L':'M')+xy.x+' '+xy.y;
    if(markTail)marks+=dot(tail,2.8);
    markTail=sparse||!connect;
    tail=prev=xy;
  }
  return `<path d="${path}" fill="none" stroke="${color}" stroke-width="2" stroke-linejoin="round" ${dash?'stroke-dasharray="5 4"':''}/>${marks}${tail?dot(tail,3.7):''}`;
 };
 return `<div class="amTipRow">${cap}<span id="amHover" class="mono">${v.unit}　·　移动鼠标查看读数</span></div>
 <svg class="amPlot" data-begin="${start}" data-end="${end}" viewBox="0 0 ${w} ${h}" role="img" aria-label="${v.label}，${a.length} 个有效点">${grid}${shape(k,'#191c20',false)}${dual?shape(v.second,'#ba652c',true):''}
 <path id="amCursor" stroke="#545b65" stroke-dasharray="2 3" visibility="hidden"/></svg>${sub}`
}
function airMedian(list){const a=list.slice().sort((x,y)=>x-y),m=a.length>>1;return a.length?(a[m]+a[(a.length-1)>>1])/2:null}


function amGraphSelect(){
 const d=airDesk, v=airColumns[d.key];
 return `<div class="spread wrap"><h2 id="amCaption">${v.label}趋势</h2>
  <div class="amSwitch" aria-label="趋势时段">${[[15,'15 分钟'],[60,'1 小时'],[360,'6 小时']].map(([value,label])=>`<button type="button" data-act="ambientSpan" data-key="${value}" aria-pressed="${value===d.span}">${label}</button>`).join('')}</div></div>`
}
function amRecovery(l){
 const s=l.Recovery,a=l.Air;
 if(!l.Connected||!s?.Ticket||!a||s.Ticket!==a.Ticket||!s.Finished||a.Reference||a.Goal||![2,8,9].includes(a.State))return '';
 const delay=t=>Number.isSafeInteger(t)&&t>=s.Finished?((t-s.Finished)/1000).toFixed(1)+' 秒':'等待合格读数';
 const q=Number(l.QueryRetries)>0?'　本次连接 USB 重读 '+Number(l.QueryRetries)+' 次。':'';
 return '<section class="card amCard"><div class="spread"><h2>扫描后恢复</h2><span class="hint">编号 '+Number(s.Ticket)+'　'+airClock(s.Finished)+'</span></div>'+
  '<div class="amReturn"><span>温湿度 <b>'+delay(s.Climate)+'</b></span><span>IAQ <b>'+delay(s.Gas)+'</b></span></div>'+
  '<p class="hint">从电脑收到识别终态算到首次读到合格样本，含 USB 轮询和等待时间。'+q+'</p></section>'
}
function ambientPage(){
 const a=currentAmbient(),v=airColumns[airDesk.key];
 return heading('空气监测','BME690　/　低功耗采样　/　本次连接',btn('exportAir','导出空气 CSV','load')+btn('view','返回采集','signal','','0'))+
 `<div class="amPage">
 <div class="amStrip" id="amStatus">${amStatus(a)}</div>
 <div class="amTiles" id="amTiles">${ambientValues(a)}</div>
 <div id="amRecovery">${amRecovery(live)}</div>
 <section class="card amCard"><div id="amChoose">${amGraphSelect()}</div><div id="amGraph">${amTrend()}</div>
 <p class="hint" id="amMeaning">${esc(v.detail)}</p></section>
 <section class="card amCard"><div class="spread"><h2>采样状态</h2><span class="hint" id="amVersion">${esc(live.Extra?.Version||'')}</span></div>
 <div id="amSource">${amSource(a)}</div><p class="hint">曲线和导出文件覆盖本次连接最近 6 小时收到的数据，断开前请先导出。CSV 记录接收时间和采样间隔。无效值留空。显示用值为墨水屏刷新前的平滑结果。</p></section>
 </div>`
}
function amReplace(id,str){
 const node=$(id);
 if(!node)return;
 const focus=node.contains(document.activeElement)?document.activeElement?.dataset.key:null;
 node.innerHTML=str;
 if(focus!=null)Array.from(node.querySelectorAll('button')).find(b=>b.dataset.key===focus)?.focus({preventScroll:true})
}
function ambientUpdate(){
 if(state.page!==5||!$('amTiles'))return;
 const a=currentAmbient();
 amReplace('amStatus',amStatus(a));amReplace('amTiles',ambientValues(a));
 amReplace('amRecovery',amRecovery(live));
 amReplace('amGraph',amTrend());amReplace('amSource',amSource(a));
 $('amMeaning').textContent=airColumns[airDesk.key].detail;
 $('amCaption').textContent=airColumns[airDesk.key].label+'趋势';
 $('amVersion').textContent=live.Connected?live.Extra?.Version||'兼容协议':'';
}
function ambientSelect(id){
 if(!Object.hasOwn(airColumns,id))return;
 airDesk.key=id;ambientUpdate()
}
function ambientSpan(id){
 if(![15,60,360].includes(Number(id)))return;
 airDesk.span=Number(id);amReplace('amChoose',amGraphSelect());ambientUpdate()
}
document.addEventListener('pointermove',event=>{
 if(state.page!==5)return;
 const g=event.target.closest('.amPlot'),tip=$('amHover'),cursor=$('amCursor');
 if(!tip||!cursor)return;
 const id=airDesk.key,v=airColumns[id];
 if(!g){cursor.setAttribute('visibility','hidden');tip.textContent=v.unit+'　·　移动鼠标查看读数';return}
 const pos=new DOMPoint(event.clientX,event.clientY).matrixTransform(g.getScreenCTM().inverse());
 const t0=Number(g.dataset.begin),t1=Number(g.dataset.end);
 const goal=t0+(t1-t0)*(pos.x-70)/792;
 const p=airDesk.points;
 let l=0,h=p.length;
 while(l<h){let mid=(l+h)>>1;if(p[mid].stamp<goal)l=mid+1;else h=mid}
 const x=[p[l-1],p[l]].filter(Boolean).sort((a,b)=>Math.abs(a.stamp-goal)-Math.abs(b.stamp-goal))[0];
 if(!x||Math.abs(x.stamp-goal)>4800||x.stamp<t0||x.stamp>t1||goal<t0||goal>t1||!airFinite(x[id])){
   cursor.setAttribute('visibility','hidden');tip.textContent=airClock(goal)+'　无有效读数';return
 }
 cursor.setAttribute('d','M'+(t1===t0?466:70+(x.stamp-t0)/(t1-t0)*792)+' 20V195');
 cursor.setAttribute('visibility','visible');
 tip.textContent=airClock(x.stamp)+'　'+airFmt(x[id],v.digits)+' '+v.unit+(v.second&&airFinite(x[v.second])?'　显示 '+airFmt(x[v.second],v.digits):'')
});
