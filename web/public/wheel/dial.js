(()=>{
'use strict';
const courses=window.inkLessons,$=id=>document.getElementById(id);
const icons={
 up:'M4 11 12 3 20 11M12 3v18',down:'M4 13l8 8 8-8M12 3v18',
 ok:'M12 3a9 9 0 1 0 .0001 0M8 12l3 3 5-6',
 back:'M9 5l-6 6 6 6M3 11h13a5 5 0 1 1 0 10h-3',
 hold:'M4 10 12 2l8 8M4 18l8-8 8 8M12 10v12',
 phone:'M6 2h12v20H6zM10 18h4M11 5h2',
 wake:'M3 9v6m5-9v12m5-15v18m5-14v10m4-7v4',
 hear:'M3 4h18v13H10l-5 4v-4H3zM7 9h10M7 13h7',
 wait:'M12 3a9 9 0 1 0 .0001 0 M12 6v6l5 2',
 done:'M4 12h16m-7-7 7 7-7 7'
};
const extra={air:['curves.html','两条曲线一起看'],read:['https://raw.githubusercontent.com/jasonBrom/BK7258-InkCard/main/examples/reader/lighthouse.epub','取走样书《雾线以北》'],home:['../InkCard-Home-Assistant.zip','下载 HA 集成'],play:['../1024.html#summit','自己推一局']};
let topic=0,at=0,unmatched=false,declined=false,mode='';
const fmt=n=>String(n).padStart(2,'0'),last=()=>courses[topic].steps.length-1;
const localHash=(n,j)=>'#'+courses[n].key+(j?'-'+(j+1):'');
function parse(){
 const m=location.hash.match(/^#([a-z]{1,12})(?:-([0-9]{1,2}))?$/);
 const i=m?courses.findIndex(x=>m[1]===x.key):-1;
 topic=i<0?0:i;
 at=i<0?0:Math.max(0,Math.min(last(),Number(m[2]||1)-1));
 unmatched=false;declined=false;render();
}
function openStep(n,j,reason=''){
 const changed=n!==topic;
 topic=n;at=j;unmatched=false;declined=reason==='declined';
 try {
  history[changed?'pushState':'replaceState'](null,'',localHash(n,j));
 }catch{location.hash=localHash(n,j)}
 render();
 if(changed||window.innerWidth<700||window.innerHeight<516){
   if(window.scrollY>0)window.scrollTo(0,0);
 }
}
function render(){
 const c=courses[topic],s=c.steps[at],end=at===last();
 document.title=s.title+' · '+c.name+' · 山岚';
 $('topic').textContent=c.name;
 $('index').textContent=fmt(at+1);$('total').textContent=fmt(c.steps.length);
 $('screen').src='screens/'+s.screen+'.png';$('screen').alt=c.name+'，'+s.title;
 $('device').setAttribute('aria-label','放大查看，'+$('screen').alt);
 $('more').href='https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/'+c.chapter+'.md';$('more').querySelector('span').textContent=c.more;
 $('headline').textContent=s.title;$('body').textContent=s.body;
 $('proof').hidden=!s.proof;
 $('switch').textContent=unmatched?'换回相同号码':'试一次号码不符';
 $('switch').setAttribute('aria-pressed',String(unmatched));
 if(s.proof)$('code').textContent=unmatched?s.proof.slice(0,-1)+(Number(s.proof.slice(-1))+3)%10:s.proof;
 $('previous').disabled=at===0;
 $('lesson').value=c.key;
 [...$('topics').children].forEach((a,i)=>{if(i===topic)a.setAttribute('aria-current','page');else a.removeAttribute('aria-current')});
 if($('progress').dataset.topic!==c.key){
  $('progress').replaceChildren();$('progress').dataset.topic=c.key;
  c.steps.forEach((step,j)=>{
   const btn=document.createElement('button');btn.title=fmt(j+1)+'　'+step.title;btn.setAttribute('aria-label',btn.title);
   btn.addEventListener('click',()=>openStep(topic,j));$('progress').append(btn);
  });
 }
 [...$('progress').children].forEach((b,i)=>{
   b.classList.toggle('visited',i<at);
   if(i===at)b.setAttribute('aria-current','step');else b.removeAttribute('aria-current');
 });
 $('log').hidden=c.key!=='air';
 $('try').parentElement.hidden=!(end&&extra[c.key]);
 if(end&&extra[c.key]){
   const [href,t]=extra[c.key];$('try').textContent=t;$('try').href=href;
   $('try').toggleAttribute('download',!href.includes('html')&&!href.startsWith('https:'));
 }
 mode=unmatched?'back':s.key;
 let action=s.action;
 if(unmatched){
   $('headline').textContent='最后一位不同，先停下';
   $('body').textContent='真实配对时，数字对不上就长按中键拒绝。等两边重新发起配对，再核对新号码。这里故意把手机上的最后一位换掉了。';
   action='长按中键，拒绝配对';
 }else if(declined){
   $('headline').textContent='已退回，重新发起配对';
   $('body').textContent=c.key==='pair'?'刚才那次已经拒绝。在「连接设备」上再按一次，重新搜索。这次看看两块屏的最后一位。':'刚才那次已经拒绝。现在重新进「Wi-Fi 配网」，让手机再搜一次。在实物上，等两边都出现新号码再核对。';
 }else if(end)action=topic<courses.length-1?'接着试　'+courses[topic+1].name:'回到空气趋势';
 $('action').textContent=action;$('symbol').setAttribute('d',icons[mode]);
}
function advance(){
 if(unmatched){openStep(topic,at-2,'declined');return;}
 if(at===last())openStep((topic+1)%courses.length,0);
 else openStep(topic,at+1);
}
function previous(){if(at>0)openStep(topic,at-1)}
function zoom(){
 $('enlarged').src=$('screen').src;$('enlarged').alt=$('screen').alt;
 $('caption').textContent=courses[topic].name+'　/　'+fmt(at+1);
 if(typeof $('detail').showModal==='function')$('detail').showModal();
 else location.assign($('screen').src);
}
courses.forEach((c,i)=>{
 const a=document.createElement('a'),k=document.createElement('span');
 k.textContent=fmt(i+1);a.href=localHash(i,0);a.append(k,document.createTextNode(c.name));
 a.addEventListener('click',e=>{if(!(e.shiftKey||e.metaKey||e.ctrlKey||e.altKey)){e.preventDefault();openStep(i,0)}});
 $('topics').append(a);
 const opt=document.createElement('option');opt.value=c.key;opt.textContent=fmt(i+1)+'　'+c.name;$('lesson').append(opt);
});
$('lesson').addEventListener('change',()=>openStep($('lesson').selectedIndex,0));
$('act').addEventListener('click',advance);
$('switch').addEventListener('click',()=>{unmatched=!unmatched;render()});
$('previous').addEventListener('click',previous);
$('restart').addEventListener('click',()=>openStep(topic,0));
$('device').addEventListener('click',zoom);$('zoom').addEventListener('click',zoom);
$('paperBox').addEventListener('click',()=>$('detail').close());$('close').addEventListener('click',()=>$('detail').close());
$('detail').addEventListener('click',e=>{if(e.target===$('detail'))$('detail').close()});
document.addEventListener('keydown',e=>{
 if(e.altKey||e.metaKey||e.ctrlKey||e.repeat||e.target===$('lesson')||$('detail').open)return;
 let action=e.key==='ArrowRight'?advance:e.key==='ArrowLeft'?previous:null;
 if(!action&&((e.key==='ArrowUp'&&['up','hold'].includes(mode))||(e.key==='ArrowDown'&&mode==='down')))action=advance;
 if(action){e.preventDefault();action()}
});
window.addEventListener('hashchange',parse);
parse();
})();
