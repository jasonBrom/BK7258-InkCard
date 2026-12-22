"use strict";
const $=(id)=>document.getElementById(id),esc=(x)=>String(x??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const symbols={
 breeze:'M3 7h10a3 3 0 1 0-3-3M2 12h17a3 3 0 1 0-3-3M4 17h9a3 3 0 1 1-3 3',
 signal:'M2 13h4l3-9 4 16 3-12 2 5h4',
 box:'M3 7l9-5 9 5v10l-9 5-9-5z M3 7l9 5 9-5M12 12v10M8 5l9 5',
 archive:'M3 4h18v5H3z M5 9v11h14V9M10 13h4',
 network:'M5 15a3 3 0 1 0 .1 0M19 15a3 3 0 1 0 .1 0M12 2a3 3 0 1 0 .1 0 M10 7L6 15M14 7l4 8M8 18h8',
 test:'M9 4h-4v17h14V4h-4M9 2h6v4H9zM8 13l3 3 5-6',
 chip:'M5 5h14v14H5zM9 9h6v6H9zM9 2v3M15 2v3M9 19v3M15 19v3M2 9h3M2 15h3M19 9h3M19 15h3',
 settings:'M3 6h6m4 0h8M3 12h11m4 0h3M3 18h3m4 0h11M9 4h4v4H9zM14 10h4v4h-4zM6 16h4v4H6z',
 book:'M12 6Q7 2 2 4v15q5-2 10 2 5-4 10-2V4q-5-2-10 2v15',
 file:'M3 6V4h7l2 3h9v13H3zM3 10h18',
 plug:'M8 3v6m8-6v6M5 9h14v2a7 7 0 0 1-14 0zM12 18v4',
 plus:'M5 12h14M12 5v14',x:'M5 5l14 14M19 5L5 19',
 play:'M7 4l12 8-12 8z',arrow:'M4 12h16M14 6l6 6-6 6',
 load:'M12 3v12M7 10l5 5 5-5M4 15v5h16v-5',
 up:'M12 15V3M7 8l5-5 5 5M4 15v5h16v-5',
 replay:'M4 10a8.5 8.5 0 1 1 1.4 7M3 4v7h7M12 7v5l4 2',
 info:'M12 3a9 9 0 1 0 .05 0 M12 11v5M12 7.5v.3',
 stop:'M5 5h14v14H5z',check:'M4 12l5 5 11-11',back:'M20 12H4m6-6-6 6 6 6',
 close:'M5 5l14 14M19 5L5 19',grid:'M3 3h7v7H3z M14 3h7v7h-7z M3 14h7v7H3z M14 14h7v7h-7z',
 sd:'M5 8l5-6h9v20H5z M11 5v4m3-4v4m3-4v4',
 shield:'M12 2L4 5v6q0 7 8 11 8-4 8-11V5z M8 11l3 3 5-5',
 layers:'M2 7l10-5 10 5-10 5zM2 12l10 5 10-5M2 17l10 5 10-5',
 tune:'M5 14V4M12 20V9M19 12V3M5 21v-3M12 5V3M19 21v-5M3 16h4m3-9h4m3 7h4'
};
const icon=name=>name?`<svg class="ico" aria-hidden="true" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="${symbols[name]||symbols.info}"/></svg>`:'';
const btn=(action,label,ico='',style='',key='',disabled=false)=>`<button type="button" data-act="${action}" data-key="${esc(key)}" class="${style.includes('link')?'':'btn '}${style}" ${disabled?'disabled':''}>${icon(ico)}${esc(label)}</button>`;
const badge=(txt,k='')=>`<span class="pill ${k}">${esc(txt)}</span>`;
const metric=(txt,val,unit='')=>`<div class="metric"><div class="hint">${esc(txt)}</div><strong>${esc(val)}${unit?`<b>${esc(unit)}</b>`:''}</strong></div>`;
const opt=(v,label,chosen)=>`<option value="${esc(v)}" ${String(chosen)===String(v)?'selected':''}>${esc(label)}</option>`;
const choices=(a,k)=>a.map((x,i)=>opt(i,x,k)).join('');
const field=(label,ctrl,hint='')=>`<label class="field"><span class="label">${label}${hint?`<small>${esc(hint)}</small>`:''}</span>${ctrl}</label>`;
const note=(txt,style='')=>`<div class="note ${style}">${txt}</div>`;
const tagTime=t=>new Date(t).toLocaleString('zh-CN',{year:'numeric',month:'2-digit',day:'2-digit',hour:'2-digit',minute:'2-digit',hour12:false});
const heading=(h,sub,actions='')=>`<div class="head"><div><h1>${h}</h1><p>${sub}</p></div><div class="actions">${actions}</div></div>`;
const empty=(i,title,sub,actions='')=>`<div class="empty">${icon(i)}<h3>${title}</h3><p>${sub}</p><div class="actions">${actions}</div></div>`;
const section=(h,action='')=>`<div class="section"><h2>${h}</h2>${action}</div>`;
const caps=['实时采集','样本库','训练模型','独立验证','写入设备','空气监测'], keys=['signal','archive','network','test','chip','breeze'];
const purposes={unmarked:'未标记',train:'训练样本',test:'独立验证',unknown:'外部干扰'};
const roles=a=>Object.entries(purposes).map(([v,x])=>opt(v,x,a)).join('');
const state={page:0,mode:'live',kind:'gas',detail:null,pointer:50,example:[],model:'',check:null,filter:'all',locked:false,selected:'',draft:null};
let home={},v={},project={},labels=[],models=[],samples=[],live={Rev:-1,Air:{},Extra:{},P:{}},timer=null;
async function call(op,data={}){
 const response=await window.mygo.call('Desktop.Call',op,JSON.stringify(data));
 return JSON.parse(response)
}
function tell(txt,bad=false){
 const box=$('toast');clearTimeout(timer);
 if($('modal').open&&bad){$('popupError').textContent=String(txt);$('popupError').className='note red show';return}
 box.textContent=String(txt);box.className=bad?'show error':'show';timer=setTimeout(()=>{box.className=''},bad?8500:3600)
}
const failure=e=>tell(e?.message||e||'操作未完成',true);
async function reload(){
 home=await call('home');v=home.State;project=v.Project;labels=project.Labels||[];
 models=home.Models||[];samples=(v.Records||[]).slice().reverse();
 if(!models.some(m=>m.Key===state.model))state.model=models[0]?.Key||'';
 state.check=state.model?await call('check',{ID:state.model}):null;
 $('picker').innerHTML=icon('file')+`<select id="project" aria-label="切换本机项目" ${live.Busy?'disabled':''}>${v.Projects.map(p=>opt(p.ID,p.Name,project.ID)).join('')}</select><button class="plain" data-act="new" aria-label="新建项目" title="新建项目">${icon('plus')}</button>`;
 $('version').textContent='v'+home.Version
}
function connection(){
 const connected=live.Connected,air=live.Air||{},extra=live.Extra||{};
 const msg=connected?(live.Busy?'设备工作中':air.Ready?'卡片空闲':'设备忙或冷却中'):(home.Port?'可连接':'未连接');
 $('lineStatus').innerHTML=`<i class="dot ${connected?'on':''}"></i><span>${connected?esc(live.Port)+'　':home.Port?esc(home.Port)+'　':''}${msg}${extra.Version&&connected?' · '+esc(extra.Version):''}</span>`;
 let c=$('connect');c.dataset.act=connected?'disconnect':'connect';c.disabled=!!live.Busy;c.className='btn small'+(connected?'':' dark');c.innerHTML=icon('plug')+(connected?'断开连接':'连接设备')
}
function render(){
 $('nav').innerHTML=caps.map((txt,i)=>`<button data-act="view" data-key="${i}" ${state.page===i?'class="active" aria-current="page"':''}>${icon(keys[i])}${txt}<span>0${i+1}</span></button>`).join('');
 connection();$('main').innerHTML=[capturePage,libraryPage,trainPage,checkPage,devicePage,ambientPage][state.page]();
 if(state.page===0){plotted();raster();updatePlan()}if(state.page===4)renderBoard();
}
function go(n){state.page=Number(n);render();window.scrollTo(0,0)}
function modal(title,content,buttons='',large=false){
 const w=$('modal');w.className=large?'large':'';
 $('dialogBody').innerHTML=`<div class="dialogHead"><h2 id="dialogTitle">${esc(title)}</h2><button data-act="dismiss" class="plain" aria-label="关闭">${icon('x')}</button></div><div class="dialogContent">${content}</div><div class="note red" id="popupError" role="alert"></div>${buttons?`<div class="dialogFoot">${btn('dismiss','取消')}${buttons}</div>`:''}`;
 if(!w.open)w.showModal();
 w.scrollTop=0;
}
function closeModal(){if($('modal').open)$('modal').close()}
// Release form IDs on dismissal, including Escape. A newer dialog may already be open.
$('modal').addEventListener('close',()=>{if(!$('modal').open)$('dialogBody').replaceChildren()});
function showChart(){
 if($('plot')){$('plot').innerHTML=chartHTML();plotted();raster()}
}
let polling=false;
async function pulse(){
 if(polling)return;polling=true;
 try{
 const raw=await window.mygo.call('Desktop.Pulse',live.Rev);
 if(!raw)return;
 const old=live;live=JSON.parse(raw);ambientObserve(live);
 connection();
 if(old.Busy&&!live.Busy){
  await reload();if(live.Problem)failure(live.Problem);else if(live.Message)tell(live.Message);
  render();return
 }
 if(state.page===0&&state.mode==='live'){
  if(old.Busy!==live.Busy||old.Connected!==live.Connected){render();return}
  if($('env'))$('env').innerHTML=envHTML();
  if($('progress'))$('progress').innerHTML=progressHTML();
  if(live.Rows?.length!==old.Rows?.length){showChart();if($('quality'))$('quality').innerHTML=qualityHTML()}
  updatePlan()
 }else if(state.page===4)renderBoard()
 else if(state.page===5)ambientUpdate()
 }finally{polling=false}
}
let updatingAir=false;
async function tick(){
 if(state.page===5&&Number($('amStatus')?.querySelector('.amState')?.dataset.seq)&&!currentAmbient().seq)ambientUpdate();
 if(state.page===0&&state.mode==='live'&&$('env')?.querySelector('[data-am-now]')&&!currentAmbient().seq)$('env').innerHTML=envHTML();
 if(updatingAir||!live.Connected||live.Busy||state.locked||$('modal').open)return;
 updatingAir=true;
 try{await call('refresh');await pulse()}catch(e){await pulse();failure(e)}finally{updatingAir=false}
}
function reset(){state.mode='live';state.detail=null;state.draft=null;state.filter='all';state.model='';state.kind='gas'}

document.getElementById('backToManager').addEventListener('click',async()=>{
  try{await window.mygo.call('Bridge.Navigate',false)}catch(e){tell(String(e),true)}
});
