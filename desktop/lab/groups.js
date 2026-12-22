"use strict";
// Mirror lab.cleanKey. The store always rechecks before accepting a batch.
function groupKey(value){
 return Array.from(value.normalize('NFKC').replace(/\p{White_Space}+/gu,' ').replace(/^ | $/g,''),
  ch=>ch==='İ'?'i':ch.toLowerCase()).join('')
}
function groupUse(p){
 return p.Role==='unknown'?purposes.unknown:'「'+purpose(p)+'」'+purposes[p.Role]
}
function groupAdvice(p,records=samples){
 if(p.Role==='unmarked')return {message:'',blocked:false,choices:[]};
 if(p.Role!=='unknown'&&!labels[p.Label])return {message:'先选择真实类别，再填写编号。',blocked:false,choices:[]};
 const key=groupKey(p.Group),all=new Set(),matching=new Map();
 let conflict;
 for(const row of records){
  const a=row.Plan;
  if(row.Issue||!a||a.Role==='unmarked'||!a.Group)continue;
  const id=groupKey(a.Group);
  all.add(id);
  if(a.Role===p.Role&&a.Label===p.Label)matching.set(id,a.Group);
  else if(id===key)conflict=a
 }
 const prefix=(p.Role==='test'?'验证-':'')+purpose(p).trim();
 let number=1,next;
 do{
  const suffix='-'+String(number++).padStart(2,'0');
  let name='';
  for(const ch of prefix){
   if(name.length+ch.length+suffix.length>48)break;
   name+=ch
  }
  next=name+suffix
 }while(all.has(groupKey(next)));
 let message='复测同一份实物请沿用原编号。';
 if(conflict)message='编号「'+conflict.Group+'」已用于'+groupUse(conflict)+'，不能用于'+groupUse(p)+'。';
 else if(matching.has(key))message='已用于'+groupUse(p)+'。复测同一份可沿用，换实物请用新编号。';
 return {blocked:!!conflict,message,next:groupKey(next)===key?null:next,choices:[...matching.values()]}
}
function updateGroup(p){
 const advice=groupAdvice(p),field=$('group'),msg=$('groupMessage'),btn=$('suggestGroup'),list=$('knownGroups');
 field.setAttribute('aria-invalid',String(advice.blocked));
 if(msg.textContent!==advice.message)msg.textContent=advice.message;
 btn.hidden=!advice.next;
 if(btn.dataset.number!==(advice.next||'')){
  btn.dataset.number=advice.next||'';
  btn.textContent=advice.next?'新实物用 '+advice.next:''
 }
 const options=JSON.stringify(advice.choices);
 if(list.dataset.values!==options){
  list.replaceChildren(...advice.choices.map(value=>new Option(value,value)));
  list.dataset.values=options
 }
 const apply=document.querySelector('#dialogBody [data-act="applyTag"]');
 if(apply)apply.disabled=advice.blocked;
 return advice.blocked
}
function useNewGroup(){
 const next=groupAdvice(readPlan()).next;
 if(!next)return;
 const field=$('group');
 field.value=next;
 field.dispatchEvent(new Event('input',{bubbles:true}));
 field.focus();field.select()
}
