if(window.self!==window.top)document.documentElement.classList.add('embedded')
const $=k=>document.getElementById(k)
const text=(k,value)=>$(k).textContent=value
const field=$('field'),work=$('work'),version=$('version'),prev=$('prev'),now=$('now')
for(const menu of [prev,now])for(let k=0;k<7;k++)menu.add(new Option(Meter.grades[k]+'　'+Meter.ranges[k],String(k)))
prev.value='3';now.value='2'
let points=[],last,photo=null,loaded=false,sim=true,zoomed=0,fade=18,batch=0
function stripe(board,f,n,marks=false){
 const g=board.getContext('2d')
 board.width=(f.w+26)*3;board.height=(60+27)*3
 const ink=+version.value?'#17191d':'white',paper=+version.value?'white':'#17191d'
 g.fillStyle='#f4f5f7';g.fillRect(0,0,board.width,board.height)
 g.fillStyle=paper;g.fillRect(39,54,3*f.w,180);g.fillStyle=ink
 for(let y=0;y<60;y++)for(let x=0;x<f.w;x++)if(f.letters[n][y*f.w+x])g.fillRect(39+3*x,54+3*y,3,3)
 if(marks)for(const [n,x] of [[1,39],[2,39+3*f.w]]){
  g.beginPath();g.arc(x,54,9,0,Math.PI*2);g.fillStyle='#fff100';g.fill();g.strokeStyle='#17191d';g.lineWidth=3;g.stroke()
  g.fillStyle='#17191d';g.textAlign='center';g.font='bold 34px Arial';g.fillText(n,x,36)
 }
}
function countPoints(a){
 const g=$('pixels').getContext('2d'),q=sourceFrames[+version.value]
 $('pixels').width=84*4;$('pixels').height=60*4
 g.fillStyle='#f3f5f7';g.fillRect(0,0,336,240);g.fillStyle='#adb6c1'
 for(let i=0;i<84*60;i++)if(q.letters[+now.value][(i%84)+Math.floor(i/84)*q.w])g.fillRect(i%84*4,Math.floor(i/84)*4,4,4)
 if(a){g.fillStyle='#0a629c';for(const i of a)g.fillRect(i%84*4,Math.floor(i/84)*4,4,4)}
}
function describe(r){
 text('delta',r?(r.delta>0.05?'+':'')+(Math.abs(r.delta)<.05?'0.0':r.delta.toFixed(1)):'—')
 text('count',r?r.count:'—')
 text('control',r?(Math.abs(r.ctrl)<.05?'0.0':r.ctrl.toFixed(1)):'—')
 countPoints(r?.oldInk)
 if(!r){
  text('report',photo?'按图示点出标签上边线的两个端点。':'请先打开照片，或试用模拟图。')
  text('detail','蓝色位置只包含上次有笔画、当前无字的区域。')
  $('report').style.borderColor='#aab6c5'
  return
 }
 const v=Math.abs(r.delta),small=v<Math.max(r.nullDist*2,3)
 const loose=r.radius===1
 text('report',sim?'模拟图中设定的差值为 '+fade+'。这里只检查能否找回已知差异。':small?'这张照片中的差异较小，或与错位对照接近。单张照片不能证明屏幕没有残影。':'旧笔画位置相对邻近底色偏'+(r.delta>0?'暗':'亮')+'。在同样光线下，对比清屏后同一等级的照片更可靠。')
 $('report').style.borderColor=sim?'#918800':'#0a629c'
 text('detail','当前字与底色的灰度差约 '+Math.round(r.range)+'。'+(loose?'可比较的区域偏小，已将当前笔画周围的避让距离放宽到 1 格。结果更容易受失焦影响。':'取样点已避开当前笔画周围 2 格。')+'八个方向错位后的绝对差中位数为 '+r.nullDist.toFixed(1)+'。')
}
function refresh(){
 const v=+version.value,f=sourceFrames[v];text('alert','');last=null
 stripe($('old'),f,+prev.value);stripe($('cur'),f,+now.value,true)
 if(sim){
  photo=Meter.bench(sourceFrames,v,+prev.value,+now.value,fade)
  points=[photo.L,photo.R];field.width=photo.width;field.height=photo.height
  const g=field.getContext('2d'),p=g.createImageData(photo.width,photo.height);
  for(let i=0;i<photo.gray.length;i++){const j=i*4;p.data[j]=p.data[j+1]=p.data[j+2]=photo.gray[i];p.data[j+3]=255}
  g.putImageData(p,0,0)
 }
 $('zero').hidden=!sim
 text('zero',fade===18?'模拟无残留':'模拟有残留')
 work.classList.toggle('demo',sim)
 text('mode',sim?'模拟演示':photo?'本机照片':'等待选择')
 text('source',sim?'模拟图 · 非实拍':photo?'本机照片':'未载入照片')
 text('size',photo?(sim?'模拟差值 '+fade:photo.width+' × '+photo.height):'')
 $('stage').hidden=!photo
 field.style.width=zoomed?[1,2,3][zoomed]*100+'%':'100%'
 $('undo').disabled=$('reset').disabled=sim||!points.length
 $('zoom').disabled=sim||!photo;text('zoom',['放大照片','再放大','适应宽度'][zoomed])
 $('clear').disabled=sim||!photo
 let hint=sim?'更改等级，或切换模拟差值。也可以打开你自己的照片。':!photo?'打开一张正面近照。':points.length===0?'第 1 点　点击标签上边线最左端。':points.length===1?'第 2 点　点击同一条线最右端。':'定位完成。可在「读数对照」查看结果。'
 if(points.length===2){
  try{last=Meter.measure(photo,sourceFrames,v,points[0],points[1],+prev.value,+now.value)}
  catch(e){text('alert',e.message);hint='本次没有可用的测量结果。'}
 }
 if(!sim&&photo)paint()
 if(last&&!sim&&window.innerWidth<=940){
  const suffix=last.delta>0.05?'偏暗':last.delta<-.05?'偏亮':''
  hint='旧笔画差值 '+Math.abs(last.delta).toFixed(1)+' '+suffix+'。往下看错位对照。'
 }
 text('instruction',hint);describe(last)
}
function paint(){
 const g=field.getContext('2d')
 g.drawImage(photo.bitmap,0,0)
 const r=Math.max(2.5,photo.width/100/(zoomed+1))
 if(last){
  g.beginPath()
  last.corners.forEach(([x,y],i)=>i?g.lineTo(x,y):g.moveTo(x,y))
  g.closePath();g.lineWidth=Math.max(.8,r/3);g.strokeStyle='#06b7e6';g.stroke()
 }
 for(const [x,y] of points){
  g.beginPath();g.arc(x,y,r,0,Math.PI*2);g.lineWidth=Math.max(1,r/4);g.fillStyle='#fff100';g.fill();g.strokeStyle='#17191d';g.stroke()
 }
}
function clearImage(){
 batch++;photo?.bitmap?.close();photo=null;last=null;points=[];zoomed=0;sim=false
 field.width=1;field.height=1;loaded=false;$('image').value=''
}
async function read(file){
 if(!file)return
 clearImage();refresh()
 const generation=batch
 let bitmap;
 try{
  if(!['image/jpeg','image/png','image/webp'].includes(file.type)||file.size>24*1024*1024)throw Error('请选择不超过 24 MiB 的 JPEG、PNG 或 WebP 照片。')
  text('instruction','正在读取照片…')
  bitmap=await createImageBitmap(file,{imageOrientation:'from-image'})
  if(generation!==batch)return
  const {width,height}=bitmap;
  if(width*height>20000000||width>8192||height>8192||width<265||height<96)throw Error('请选取标签的近照。支持不超过 2,000 万像素、长边不超过 8,192 像素的图片。')
  field.width=width;field.height=height;
  const g=field.getContext('2d');g.drawImage(bitmap,0,0)
  const pixels=g.getImageData(0,0,width,height).data,gray=new Uint8Array(width*height)
  for(let k=0,i=0;i<gray.length;i++,k+=4)gray[i]=Math.round((pixels[k]*.2126+pixels[k+1]*.7152+pixels[k+2]*.0722)*pixels[k+3]/255+255-pixels[k+3])
  photo={width,height,gray,bitmap};bitmap=null;loaded=true;refresh()
 }catch(e){
  if(generation!==batch)return
  clearImage();refresh();text('alert',e.name==='Error'?e.message:'照片未能解码，请用普通 JPEG 或 PNG 照片。')
 }finally{bitmap?.close()}
}
field.onclick=e=>{
 if(!photo||sim||!loaded)return;
 const b=field.getBoundingClientRect();
 const x=(e.clientX-b.left)*photo.width/b.width,y=(e.clientY-b.top)*photo.height/b.height;
 if(points.length===2)points=[];
 points.push([x,y]);refresh()
}
for(const el of [version,prev,now])el.onchange=()=>{if(el===version)points=[];refresh()}
$('choose').onclick=()=>$('image').click()
$('image').onchange=()=>{const f=$('image').files[0];$('image').value='';read(f)}
$('example').onclick=()=>{clearImage();sim=true;fade=18;prev.value='3';now.value='2';refresh()}
$('clear').onclick=()=>{clearImage();refresh()}
$('zero').onclick=()=>{if(sim){fade=18-fade;refresh()}}
$('undo').onclick=()=>{points.pop();refresh()}
$('reset').onclick=()=>{points=[];refresh()}
$('zoom').onclick=()=>{
 const x=(work.scrollLeft+work.clientWidth/2)/work.scrollWidth,y=(work.scrollTop+work.clientHeight/2)/work.scrollHeight;
 zoomed=(zoomed+1)%3;refresh();
 work.scrollLeft=work.scrollWidth*x-work.clientWidth/2;work.scrollTop=work.scrollHeight*y-work.clientHeight/2
}
window.addEventListener('pagehide',()=>{clearImage();refresh()})
refresh()
