"use strict";
const profile=[[320,5],[100,2],[100,10],[100,30],[200,5],[200,5],[200,5],[320,5],[320,5],[320,5]];
const compact=x=>x>=1e6?(x/1e6).toFixed(2)+' MΩ':x>=1000?(x/1000).toFixed(1)+' kΩ':x+' Ω';
const num=(n,k=1)=>Number.isFinite(n)?n.toFixed(k):'—';
const plus=n=>(n>0?'+':'')+num(n,2);
const pct=n=>num(n*100)+'%';
const spanTime=(n)=>{const sec=Math.round(n*10.78);return Math.floor(sec/60)+' 分 '+String(sec%60).padStart(2,'0')+' 秒'};
function activeData(){
 if(state.mode==='example')return state.example.slice(0,state.pointer);
 if(state.mode==='record')return state.detail?.Raw||[];
 return live.Rows||[];
}
function chartHTML(){
 const rows=activeData(),has=rows.length>0,gas=has&&state.kind==='gas',c=rows.at(-1);
 let peak=gas?Math.max(...c.P.map(p=>p.Ohms)):320;
 const mode=state.mode==='example'?'历史回放':state.mode==='record'?'已归档':live.Busy&&live.Mode==='collect'?'采集中':has?'已结束':'待采集';
 return `<div class="section"><div class="row"><h2>${gas?'气阻指纹':'加热程序'}</h2>${badge(mode,state.mode==='example'?'warm':has?'green':'')}</div><div class="seg"><button data-act="chart" data-key="gas" class="${gas?'selected':''}" ${has?'':'disabled'}>气阻</button><button data-act="chart" data-key="heat" class="${gas?'':'selected'}">加热</button></div></div>
 <div class="graphHeader"><div><div class="hint">${gas?'本轮峰值':'最高目标温度'}</div><strong>${gas?compact(peak).split(' ')[0]:peak}</strong><b>${gas?compact(peak).split(' ')[1]:'℃'}</b></div><div class="hint">${gas?'有效轮次 '+rows.length+' · 设备序号 '+c.Seq:'HP-354 · 10 步'}<br>${gas?'横轴按加热步骤排列':'10.78 秒 / 周期'}</div></div>
 <div class="chartplot"><svg id="chart" class="graph" role="img" aria-label="${gas?'各加热步的实测气阻，对数纵轴':'HP-354 每个加热步骤的设定温度'}"></svg><div class="tip" id="tip" hidden></div></div>
 <div class="stepgrid">${profile.map(([t,d],i)=>`<div data-step="${i}" style="background:${t===320?'#fff584':t===200?'#e0e3e8':'#f2f3f5'}"><b>${t}°</b><small>${(d*.14).toFixed(2)}s</small></div>`).join('')}</div>
 <div class="plotfoot"><span><i class="swatch"></i>${gas?'本轮气阻':'设定温度'}${gas&&rows.length>1?'　<i class="swatch ghost"></i> 上轮':''}</span><span>${gas?'Ω · 对数刻度':'按步骤等宽 · 下方为实际时长'}</span></div>`
}
function plotted(){
 const svg=document.querySelector('#chart');
 if(!svg)return;
 const rows=activeData(),c=rows.at(-1),gas=!!c&&state.kind==='gas';
 const w=svg.clientWidth||590,h=svg.clientHeight||215;
 const pad=gas?51:36,r=13,a=16,b=h-26,dy=b-a,dx=(w-r-pad)/10;
 const x=i=>pad+dx*(i+.5);document.querySelector(".stepgrid").style.marginLeft=pad+"px";
 const vals=gas?c.P.map(p=>p.Ohms):profile.map(p=>p[0]);
 const prev=gas&&rows.length>1?rows.at(-2).P.map(p=>p.Ohms):[];
 const lo=gas?Math.floor(Math.log10(Math.min(...vals,...prev))):0,hi=gas?Math.max(lo+1,Math.ceil(Math.log10(Math.max(...vals,...prev)))):400;
 const y=v=>b-dy*((gas?Math.log10(v):v)-lo)/(hi-lo);
 const labels=gas?Array.from({length:hi-lo+1},(_,k)=>10**(lo+k)):[0,100,200,300,400];
 let markup=`<defs><linearGradient id="fade" x1="0" y1="0" x2="0" y2="1"><stop offset="0%" stop-color="#efd500" stop-opacity=".24"/><stop offset="100%" stop-color="#efd500" stop-opacity=".025"/></linearGradient></defs>`;
 const axisV=v=>v>=1e6?(v/1e6)+'M':v>=1e3?(v/1e3)+'k':v;
 markup+=labels.map(t=>`<path d="M${pad} ${y(t)}H${w-r}" class="tick"/><text x="${pad-9}" y="${y(t)+4}" text-anchor="end">${axisV(t)}</text>`).join('');
 const line=(v)=>v.map((t,k)=>(k?'L':'M')+x(k)+' '+y(t)).join(' ');
 const d=gas?line(vals):vals.map((t,k)=>(k?'V'+y(t):'M'+pad+' '+y(t))+'H'+(pad+dx*(k+1))).join('');
 markup+=`<path d="${d}L${gas?x(9):w-r} ${b}L${gas?x(0):pad} ${b}Z" fill="url(#fade)"/>`;
 if(prev.length)markup+=`<path d="${line(prev)}" fill="none" stroke="#818995" stroke-width="1.6" stroke-dasharray="4 3" />`;
 markup+=`<path d="${d}" stroke="#191c20" stroke-width="2.4" stroke-linejoin="round" fill="none"/>`;
 for(let i=0;i<10;i++){
  markup+=`<circle cx="${x(i)}" cy="${y(vals[i])}" r="3.8" stroke="#191c20" stroke-width="2" fill="#fff"/><text x="${x(i)}" y="${h-5}" text-anchor="middle">${String(i+1).padStart(2,'0')}</text><rect class="hit" x="${pad+i*dx}" y="0" width="${dx}" height="${h}" data-step="${i}" tabindex="0" aria-label="步骤 ${i+1} · ${gas?compact(vals[i]):vals[i]+' ℃'}"/>`
 }
 svg.setAttribute('viewBox',`0 0 ${w} ${h}`);svg.innerHTML=markup;
 const tip=document.querySelector('#tip');
 const clear=()=>{tip.hidden=true;document.querySelectorAll('[data-hot]').forEach(e=>e.removeAttribute('data-hot'))};
 document.querySelectorAll('[data-step]').forEach(el=>{
  const i=Number(el.dataset.step);
  function show(){
   clear();document.querySelector('.stepgrid [data-step="'+i+'"]')?.setAttribute('data-hot','');
   let p=c?.P[i];
   tip.innerHTML=`步骤 ${String(i+1).padStart(2,'0')}　${(profile[i][1]*.14).toFixed(2)} s<br><strong>${gas?compact(p.Ohms):profile[i][0]+' ℃'}</strong>`+(gas?`<br>${num(p.CentiC/100,2)} ℃　${num(p.CentiRH/100,2)} %RH<br>${num(p.Pa/100,2)} hPa`:'');
   tip.hidden=false;tip.style.left=Math.max(1,Math.min(x(i)-74,w-tip.offsetWidth-1))+'px'
  }
  el.onmouseenter=el.onfocus=show;el.onmouseleave=el.onblur=clear;
 })
}
function heat(cs){
 if(!cs.length)return '';
 const keys=new Set(cs.map(c=>c.Seq));let span=cs.at(-1).Seq-cs[0].Seq+1;
 if(span>240)return '';
 return `<div class="heatmap">${Array.from({length:span},(_,i)=>{let k=cs[0].Seq+i,ok=keys.has(k);return `<span class="${ok?'valid':'rejected'}" title="第 ${k} 轮 · ${ok?'有效':'缺失'}"></span>`}).join('')}</div>`
}
function compareFirst(rows){
 const m=Math.min(5,Math.max(1,Math.floor(rows.length/2)));
 const med=a=>{a.sort((x,y)=>x-y);return (a[Math.floor((a.length-1)/2)]+a[Math.floor(a.length/2)])/2};
 const delta=k=>(med(rows.slice(-m).map(c=>c.P[0][k]))-med(rows.slice(0,m).map(c=>c.P[0][k])))/100;
 return [delta('CentiC'),delta('CentiRH'),m]
}
window.addEventListener('resize',()=>{clearTimeout(window.graphTimer);window.graphTimer=setTimeout(plotted,75)});

// A fixed, per-step reference avoids treating the heater sweep itself as
// a change in the environment. Preserve each observed counter gap.
function raster(){
 const card=$('fingerprint');
 if(!card)return;
 const cs=activeData(),n=cs.length;
 card.hidden=n<2;
 if(n<2){card.innerHTML='';return}
 const median=v=>{const a=[...v].sort((a,b)=>a-b);return (a[(a.length-1)>>1]+a[a.length>>1])/2};
 const slots=[];
 let holes=0;
 for(let i=0;i<n;i++){
  if(i>0){
   const gap=cs[i].Seq-cs[i-1].Seq-1;
   if(gap>0){holes+=gap;slots.push({gap})}
  }
  slots.push({i})
 }
 let stat=profile.map((_,j)=>{
  const v=cs.map(x=>x.P[j].Ohms),m=median(v);
  return [m,median(v.map(x=>Math.abs(x-m)))*100/m]
 });
 const shade=q=>{
  let a=Math.min(1,Math.sqrt(Math.abs(Math.log2(q))));
  let target=q<1?[192,72,22]:[39,78,138],c=[244,245,246];
  return 'rgb('+c.map((v,i)=>Math.round(v*(1-a)+target[i]*a)).join(',')+')'
 };
 const titles=profile.map(([t],j)=>`<div>${String(j+1).padStart(2,'0')}<span>${t}°</span></div>`).join('');
 const graph=profile.map((a,j)=>slots.map(x=>x.gap?
  `<i class="absent" title="缺失 ${x.gap} 轮"></i>`:
  `<i data-cell="${x.i}-${j}" style="background:${shade(cs[x.i].P[j].Ohms/cs[0].P[j].Ohms)}"></i>`).join('')).join('');
 card.innerHTML=section('十步气阻变化',badge(n+' 轮 · '+holes+' 轮缺失'))+
 `<p class="hint top8">每列为一轮，按同一步骤对比首轮。斜纹表示序号间断。</p>
 <div class="raster top16"><div class="rlabels">${titles}</div>
 <div id="matrix" class="gridplot" tabindex="0" role="group" aria-label="十步气阻变化，用方向键查看数值" style="grid-template-columns:${slots.map(x=>x.gap?'3px':'minmax(0,1fr)').join(' ')}">${graph}</div></div>
 <div class="axis hint"><span>第 ${cs[0].Seq} 轮</span><span>第 ${cs.at(-1).Seq} 轮</span></div>
 <div class="scale hint"><span>≤ 0.5 倍</span><i></i><span>首轮</span><i></i><span>≥ 2 倍</span></div>
 <div class="matrixdetail" id="matrixdetail" aria-live="polite"></div>`;
 const pick=$('matrix'),d=$('matrixdetail');
 let step=0,col=n-1;
 function choose(i,j){
   col=Math.max(0,Math.min(n-1,i));step=Math.max(0,Math.min(9,j));
   let row=cs[col],p=row.P[step],v=p.Ohms;
   pick.querySelector('.picked')?.classList.remove('picked');
   pick.querySelector('[data-cell="'+col+'-'+step+'"]').classList.add('picked');
   d.innerHTML=`<div class="spread wrap"><b>第 ${row.Seq} 轮 · 第 ${step+1} 步</b><span>${compact(v)}　${plus(100*(v/cs[0].P[step].Ohms-1))}%</span></div>
   <div class="hint top8">同一步中位数 ${compact(stat[step][0])}　·　相对中位绝对偏差 ${num(stat[step][1],2)}%</div>`;
 }
 pick.onpointermove=pick.onclick=e=>{if(e.target.dataset.cell)choose(...e.target.dataset.cell.split('-').map(Number))};
 pick.onkeydown=e=>{
   const v={ArrowLeft:[-1,0],ArrowRight:[1,0],ArrowDown:[0,1],ArrowUp:[0,-1]}[e.key];
   if(v){e.preventDefault();choose(col+v[0],step+v[1])}
 };
 choose(col,step)
}
