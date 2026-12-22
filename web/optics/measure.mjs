/* Pixel-space diagnostics for the seven IAQ grades. The geometry is fixed from the
   lines of the current label before samples from a previous glyph are considered.
   Pure arithmetic with no DOM, storage, capture or network. */
export const Meter = (()=>{
 const grades=['优','良','中','较差','差','很差','极差'];
 const ranges=['0 – 50','51 – 100','101 – 150','151 – 200','201 – 250','251 – 350','351 – 500'];
 const clamp=(x,l,h)=>Math.max(l,Math.min(x,h)), order=(a,b)=>a-b;
 const median=x=>{if(!x.length)throw Error('没有足够的有效点。');const a=x.slice().sort(order);return (a[(a.length-1)>>1]+a[a.length>>1])*.5};
 function masks(src){
  return src.map(({w,h,source})=>({w,h,letters:source.map(s=>{
   const a=atob(s);return Uint8Array.from({length:w*h},(_,i)=>(a.charCodeAt(i>>3)>>(7-i%8))&1);
  })}));
 }
 function readGray(a,width,height,x,y) {
  const i=Math.floor(x-=.5),j=Math.floor(y-=.5);
  if(i<0 || i>=width-1 || j<0 || j>=height-1)return NaN;
  const u=x-i,v=y-j,k=j*width+i;
  return ((1-u)*a[k]+u*a[k+1])*(1-v)+((1-u)*a[k+width]+u*a[k+width+1])*v;
 }
 function fit(points,min,what){
  if(points.length<min)throw Error('无法识别'+what+'。请点在上边线的两个端点，照片中保留完整标签。')
  let use=points,m=0,b=0,res=0
  for(const limit of [3.8,2,1.2,.85,.85]){
   const n=use.length;
   if(n<min)throw Error(what+'不清楚。请检查反光、对焦或两个端点的位置。')
   let sx=0,sy=0,xx=0,xy=0;
   for(const [x,y] of use){sx+=x;sy+=y;xx+=x*x;xy+=x*y}
   if(n*xx-sx*sx<.01)throw Error('边线长度不足。')
   m=(n*xy-sx*sy)/(n*xx-sx*sx);b=(sy-m*sx)/n;
   use=points.filter(([x,y])=>Math.abs(m*x+b-y)<=limit);
  }
  if(use.length<min||Math.abs(m)>.25)throw Error(what+'倾斜太大。尽量正对屏幕拍摄。')
  res=median(use.map(([x,y])=>Math.abs(y-m*x-b)));
  if(res>.51)throw Error(what+'定位不稳定。请换清晰的照片。')
  return {m,b,res,n:use.length,at:x=>m*x+b};
 }
 function cross(v,h){
  const x=(v.m*h.b+v.b)/(1-v.m*h.m);return [x,h.at(x)]
 }
 function project(a,b,c,d,w,h){
  // The inverse map is only evaluated at known screen pixel sites.
  const points=[a,b,c,d],source=[[0,0],[w,0],[0,h],[w,h]],rows=[];
  points.forEach(([u,v],i)=>{const [x,y]=source[i];
   rows.push([x,y,1,0,0,0,-u*x,-u*y,u],[0,0,0,x,y,1,-v*x,-v*y,v])
  });
  for(let i=0;i<8;i++){
   let k=i;for(let j=i+1;j<8;j++)if(Math.abs(rows[j][i])>Math.abs(rows[k][i]))k=j;
   [rows[k],rows[i]]=[rows[i],rows[k]];const v=rows[i][i];
   if(Math.abs(v)<1e-8)throw Error('两个端点的位置不正确。');
   for(let j=i;j<9;j++)rows[i][j]/=v;
   for(let j=0;j<8;j++)if(j!==i){
    const m=rows[j][i];for(let t=i;t<9;t++)rows[j][t]-=m*rows[i][t]
   }
  }
  const t=rows.map(x=>x[8]);
  return (x,y)=>{const r=t[6]*x+t[7]*y+1;return [(t[0]*x+t[1]*y+t[2])/r,(t[3]*x+t[4]*y+t[5])/r]}
 }
 function edges(img,w,version,L,R){
  const {width,height,gray}=img;
  const dx=R[0]-L[0],dy=R[1]-L[1],ratio=Math.hypot(dx,dy)/w;
  if(!(ratio>=1.35&&dx>0&&Math.abs(dy/dx)<.65))throw Error('请从左到右点上边线。标签宽度在原图中至少需要 265 像素，尽量横平。');
  const pos=(x,y)=>[L[0]+(dx*x-dy*y)/w,L[1]+(dy*x+dx*y)/w];
  const light=(x,y)=>{const [u,v]=pos(x,y);return readGray(gray,width,height,u,v)};
  // Seek the directed outer edge. The distance term is small and only
  // affects near ties with a neighbouring row of text. No former glyph here.
  function boundary(get,center,span,sign,thin){
   const response=k=>sign*(get(k+.7)-get(k-.7));
   let best=-1,at=0;
   for(let j=-span*4;j<=span*4;j++){
    const x=center+j/4;
    const strength=response(x);
    const match=thin ? .64*strength-.36*response(x+2*(sign===1?-1:1)) : strength;
    const merit=match-.65*Math.abs(x-center);
    if(strength>18&&merit>best){at=x;best=merit}
   }
   if(best<14)return NaN;
   let sum=0,weight=0;
   for(let j=-6;j<=6;j++){
    const t=at+j/4,wt=Math.max(0,response(t));
    weight+=wt;sum+=wt*t;
   }
   return sum/weight
  }
  function horizontal(top){
   const points=[];
   for(let x=13;x<w-20;x+=1.5){
    const z=boundary(y=>light(x,y),top?0:60,top?11:15,top?-1:1,version===1);
    if(Number.isFinite(z))points.push([x,z])
   }
   return fit(points,69,top?'上边线':'下边线')
  }
  const top=horizontal(true),bottom=horizontal(false),left=[],right=[];
  if(Math.abs(top.at(0))>11||Math.abs(top.at(w))>11)throw Error('上边线偏离所选位置，请重选。')
  for(let y=7;y<54;y+=.75){
   const cy=top.at(0)+(bottom.at(0)-top.at(0))*y/60;
   const x=boundary(t=>light(t,cy),0,13,-1,false);
   if(Number.isFinite(x))left.push([cy,x]);
   if(!version&&y<42){
    const h=top.at(w)+(bottom.at(w)-top.at(w))*y/60;
    const x1=boundary(t=>light(t,h),w,13,1,false);
    if(Number.isFinite(x1))right.push([h,x1]);
   }
  }
  const side=fit(left,36,'左边线');
  const mid=top.at(85),bottomY=bottom.at(85),dif=bottomY-mid;
  if(dif<47||dif>73||Math.abs(side.at(0))>11)throw Error('定位后的高宽比例不对，请对准上边线两端。')
  if(version){
   // 4.0.6 has an open right side. Its centre rule runs from x=84 to 86.
   for(let y=19;y<41;y+=.5){
    const q=mid+(bottomY-mid)*y/60;
    const expected=85+side.at(q)*.56;
    let best=14,where=0;
    const weight=p=>(light(p-1.9,q)+light(p+1.9,q)-light(p-.32,q)-light(p+.32,q))/2;
    for(let j=-36;j<=36;j++){
     const p=expected+j*.25,s=weight(p)-Math.abs(p-expected)*1.2;
     if(s>best){best=s;where=p}
    }
    if(best>14){
     let sum=0,n=0;
     for(let j=-6;j<=6;j++){
      const p=where+j*.25,wt=Math.max(0,weight(p));sum+=wt*p;n+=wt
     }
     if(n>0)right.push([q,sum/n]);
    }
   }
  }
  const mark=fit(right,version?26:30,version?'中间竖线':'右边线');
  const u=version?85:w;
  const points=[cross(side,top),cross(mark,top),cross(side,bottom),cross(mark,bottom)];
  for(let i=0;i<4;i+=2)if(Math.abs((points[i+1][0]-points[i][0])/u-1)>.15)throw Error('对齐后的宽度不一致。请检查所选版本。');
  if(Math.abs(mark.m-side.m)>.095)throw Error('边缘不够清晰。请正对屏幕拍摄。');
  const trans=project(...points.map(p=>pos(...p)),u,60);
  const sample=(x,y)=>readGray(gray,width,height,...trans(x,y));
  return {sample,trans,ratio,err:Math.max(top.res,bottom.res,side.res,mark.res)}
 }
 function numeric(data,sample,ver,from,to,radius=2){
  const {letters,w}=data;
  const old=letters[from],now=letters[to],down=ver?-1:1,n=84;
  function avg(x,y){
   const v=.25*(sample(x+.25,y+.25)+sample(x+.25,y+.75)+sample(x+.75,y+.25)+sample(x+.75,y+.75));
   if(!Number.isFinite(v))throw Error('标签四周需要留出空隙，请重新拍摄。');
   return v
  }
  function hits(bits,x,y,r){
   let a=0;
   for(let i=y-r;i<=y+r;i++)for(let j=x-r;j<=x+r;j++)a+=bits[i*w+j];
   return a
  }
  const samples=[],back=new Uint8Array(n*60),field=new Float32Array(n*60);
  const allY=[],text=[],paper=[],zones=[];
  for(let y=6;y<=53;y++)for(let x=6;x<=77;x++){
   const j=y*n+x,k=y*w+x,v=field[j]=avg(x,y);
   allY.push([k,down*v]);
   if(now[k]&&hits(now,x,y,1)>=5)text.push(v);
   if(hits(now,x,y,radius))continue;
   if(!hits(old,x,y,1)){
    paper.push(v);back[j]=1;
   }
   if(old[k]&&hits(old,x,y,1)>=(radius===2?5:4))zones.push(j)
  }
  const scores=letters.map((bits,i)=>{
   let a=0,b=0,c=0,d=0;
   for(const [k,y] of allY){
    if(bits[k]){a+=y;b++}else{c+=y;d++}
   }
   return {i,s:(a/b-c/d)*Math.sqrt(b*d)/(b+d)}
  }).sort((a,b)=>b.s-a.s);
  if(scores[0].i!==to || scores[0].s<7 || scores[1].s>scores[0].s*.92){
   if(scores[0].i!==to&&scores[0].s>12&&scores[1].s<scores[0].s*.89)
    throw Error('字形更接近「'+grades[scores[0].i]+'」。请核对当前等级和对齐位置。');
   throw Error('当前等级与照片的笔画无法明确对应。请核对版本、等级和所点端点。')
  }
  const white=median(paper),face=median(text),range=down*(face-white);
  if(!Number.isFinite(range)||range<43)throw Error('前景和底色差距太小。请避开反光，检查曝光和端点。');
  for(const j of zones){
   const x=j%n,y=Math.floor(j/n),p=[];
   for(let dy=-7;dy<=7;dy++)for(let dx=-7;dx<=7;dx++){
    const dist=dy*dy+dx*dx;
    if(dist<9||dist>49 || x+dx<6 || x+dx>77 || y+dy<6 || y+dy>53)continue;
    const pos=j+dy*n+dx;
    if(back[pos])p.push(pos);
   }
   if(p.length>=(radius===2?8:5))samples.push([j,p])
  }
  if(samples.length<36&&radius===2)return numeric(data,sample,ver,from,to,1);
  if(samples.length<28)throw Error('这两个字形可比较的笔画过少，请换一组等级。');
  const stats=(f)=>median(samples.map(([j,p])=>median(p.map(k=>f[k]))-f[j]));
  const delta=stats(field),control=[];
  const shifted=new Float32Array(field.length),list=[];
  for(let k=0;k<field.length;k++)if(back[k])list.push(k);
  for(const [k] of samples)list.push(k);
  for(const dx of [-7,0,7])for(const dy of [-7,0,7]){
   if(!(dx||dy))continue;
   for(const i of list)shifted[i]=avg(i%n+dx,Math.floor(i/n)+dy);
   control.push(stats(shifted))
  }
  const ctrl=median(control),nullDist=median(control.map(k=>Math.abs(k)));
  const left=samples.filter(([i])=>i%84<42).length;
  const dark=samples.filter(([i,p])=>field[i]<median(p.map(k=>field[k]))).length;
  return {delta,ctrl,radius,nullDist,range,oldInk:samples.map(([j])=>j),left,white,face,count:samples.length,dark,score:scores[0].s}
 }
 function measure(img,frames,version,left,right,from,to){
  if(from===to)throw Error('两次等级相同，没有旧字可对照。');
  if(!(from>=0&&from<7&&to>=0&&to<7))throw Error('需要选出上一次和当前等级。');
  const frame=frames[version],ew=edges(img,frame.w,version,left,right);
  const m=numeric(frame,ew.sample,version,from,to);
  return {...m,ratio:ew.ratio,err:ew.err,corners:[[0,0],[frame.w,0],[frame.w,60],[0,60]].map(p=>ew.trans(...p))}
 }
 // A deterministic bench pattern. Not a model of the panel's optical response.
 function bench(frames,version,from,to,defect=18,setup={}){
  const f=frames[version],{w,h,letters}=f;
  const scale=setup.scale||3,tilt=setup.tilt||0,skew=setup.skew||0;
  const L=[14*scale,(16+Math.abs(tilt)*w)*scale],R=[L[0]+w*scale,L[1]+tilt*w*scale];
  const width=Math.ceil((w+28+Math.abs(skew)*h)*scale),height=Math.ceil((h+32+Math.abs(tilt)*w*2)*scale);
  const gray=new Uint8Array(width*height);
  for(let j=0;j<height;j++)for(let i=0;i<width;i++){
   let total=0;
   for(let b of [.25,.75])for(let a of [.25,.75]){
    const u=(i+a-L[0])/scale,v=(j+b-L[1])/scale;
    const y=Math.floor((v-u*tilt)/(1-skew*tilt)),x=Math.floor((u-v*skew)/(1-skew*tilt));
    let t=199;
    if(x>=0&&x<w&&y>=0&&y<h){
     const k=y*w+x;
     if(!!letters[to][k]===!!version)t=42;
     if(letters[from][k]&&!letters[to][k])t-=defect;
    }
    total+=t;
   }
   gray[j*width+i]=clamp(Math.round(total/4+5*i/width+1.7*Math.cos(i+j*43)),0,255);
  }
  return {width,height,gray,L,R}
 }
 return {masks,grades,ranges,measure,bench}
})();
