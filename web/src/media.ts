import {luminance,quarters,raster,validPhoto,makePrint,readPrint,type Method,type Bitmap} from './print'
import {readGame} from "./game"
import {check,crc32,encoder,put,str,u16,u32,Type,LIMIT,isOriginal} from './protocol'

// Files accepted by control_file.inc. The name on the PC is never used
// as a TF path. Preserve the original UTF-8 bytes for book and cover CRCs.
export function validate(t:Type,b:Uint8Array){
  check(b.length>0&&b.length<=LIMIT[t],'文件为空或超过上限')
  const tag=str(b.subarray(0,4))
  if(isOriginal(t)){
    if(t===10||t===16)check(b.length>=22&&tag==='PK\x03\x04','不是有效的 EPUB / DOCX 容器')
    if([11,12,13,19].includes(t))check(b.length>=94&&['BOOKMOBI','TEXtREAd'].includes(str(b.subarray(60,68))),'需要 MOBI、KF8 或 PalmDOC 格式的原书')
    if([14,15,17,18].includes(t))check(b.length>=2&&tag.slice(0,2)!=='PK','请选取文本原件')
    return b
  }
  switch(t){
    case 1:
      validPhoto(b)
      break
    case 2:{
      let s=''
      try{s=new TextDecoder('utf-8',{fatal:true}).decode(b)}catch{throw new Error('请先将文本另存为 UTF-8')}
      check(!!s.trim()&&!/[\u0000-\u0008\u000b\u000c\u000e-\u001f\u007f]/.test(s),'文本为空或含有不支持的控制字符')
      break
    }
    case 3:{
      check(b.length>=28&&tag==='ICV1'&&crc32(b.subarray(8))===u32(b,4),'书封文件校验失败')
      const w=u16(b,20),h=u16(b,22)
      check(w<=384&&h<=400&&!!w===!!h&&b[24]>0&&b[24]<=120&&b[25]<=72&&!b[26]&&!b[27]&&b.length===28+b[24]+b[25]+Math.ceil(w/8)*h,'书封尺寸或书名格式不正确')
      break
    }
    case 4:readGame(b);break
    case 5:{
      const text=new TextDecoder('utf-8',{fatal:true}).decode(b)
      check(!/[\p{Cc}\p{Cf}\p{Zl}\p{Zp}\u{10000}-\u{10FFFF}]/u.test(text)&&!/^http:\/\//i.test(text),'请使用单行可见文字或 HTTPS 链接')
      if (text.startsWith('https://')){
        const host=text.slice(8).split(/[/?#]/)[0]
        check(/^[!-~]+$/.test(text)&&!text.includes('\\')&&host.split('.').every(x=>/^[a-z0-9]([a-z0-9-]*[a-z0-9])?$/i.test(x)),'请使用完整的 HTTPS 域名，不带端口和空格')
      }else check(b.length<=38,'普通文本最多 38 个 UTF-8 字节')
      break
    }
    case 6:
      check((b.length===2141&&tag==='ICM3'&&b[5]===0&&u16(b,6)===2001||b.length===356&&tag==='ICL1'&&b[5]===10&&b[6]===98&&b[7]===1)&&b[4]>=2&&b[4]<=4&&crc32(b.subarray(0,b.length-4))===u32(b,b.length-4),'需要带有输出标签和 CRC 的 ICM3 或 ICL1 模型包。原始博世配置请先用桌面实验室打包')
      modelLabels(b)
  }
  return b
}
export function makePhoto(pixels:Uint8Array) {
  check(pixels.length===48000,'图片像素数不对')
  const b=new Uint8Array(48012)
  b.set([66,75,71,49,224,1,32,3]);put(b,8,crc32(pixels));b.set(pixels,12)
  return b
}
export function makeJacket(book:Uint8Array,title:string,author:string,art?:{pixels:Uint8Array,w:number,h:number}){
  const t=encoder.encode(title.trim()),a=encoder.encode(author.trim())
  check(t.length>0&&t.length<=120&&a.length<=72&&!/[\x00-\x1f]/.test(title+author),'请缩短书名或作者，且不要换行')
  const b=new Uint8Array(28+t.length+a.length+(art?.pixels.length||0))
  b.set(encoder.encode('ICV1'))
  put(b,8,book.length);put(b,12,crc32(book.subarray(0,512)));put(b,16,crc32(book))
  if(art){
    const view=new DataView(b.buffer)
    view.setUint16(20,art.w,true);view.setUint16(22,art.h,true)
    b.set(art.pixels,28+t.length+a.length)
  }
  b[24]=t.length;b[25]=a.length;b.set(t,28);b.set(a,28+t.length)
  put(b,4,crc32(b.subarray(8)))
  return validate(3,b)
}
export function halftone(rgba:Uint8ClampedArray,w:number,h:number,contrast=1,mode:Method='dither'){
  return raster(luminance(rgba,contrast),w,h,mode)
}
export async function picture(file:File,book=false,fit:'fit'|'fill'='fit',contrast=1,mode:Method='dither',packed=false):Promise<Bitmap> {
  check(file.size<=24*1024*1024&&/^image\/(png|jpeg|webp|bmp)$/.test(file.type),'请选择不超过 24 MB 的 PNG、JPEG、WebP 或 BMP 图片')
  const bmp=await createImageBitmap(file)
  try{
    check(bmp.width*bmp.height<=50000000,'请先缩小图片')
    const scale=(fit==='fit'||book?Math.min:Math.max)((book?384:480)/bmp.width,(book?400:800)/bmp.height)
    const dw=Math.max(1,Math.round(scale*bmp.width)),dh=Math.max(1,Math.round(scale*bmp.height))
    const w=book?dw:480,h=book?dh:800
    const k=bmp.width>=dw*2&&bmp.height>=dh*2?2:1
    const cvs=document.createElement('canvas');cvs.width=w*k;cvs.height=h*k
    const c=cvs.getContext('2d',{willReadFrequently:true})!
    c.fillStyle='white';c.fillRect(0,0,w*k,h*k)
    c.imageSmoothingQuality='high'
    c.drawImage(bmp,k*Math.round((w-dw)/2),k*Math.round((h-dh)/2),dw*k,dh*k)
    const rgba=c.getImageData(0,0,w*k,h*k).data
    const luma=k===2?quarters(rgba,w,h,contrast):luminance(rgba,contrast)
    if(!book&&packed)return readPrint(makePrint(luma,mode))
    return {w,h,pixels:raster(luma,w,h,mode),tones:book?undefined:luma}
  }finally{bmp.close()}
}
// A display pixel may cover many individual ink dots. Integrate the exact
// overlap rather than sampling four neighbours (which aliases a Bayer grid).
// Coordinates are in 1/dw and 1/dh source pixels. Padding bits never count.
export function previewLuma(b:Uint8Array,w:number,h:number,dw:number,dh:number){
  const stride=Math.ceil(w/8),full=w===480&&h===800
  const planes=full&&b.length===192000?4:full&&b.length===96000?2:1
  const second=planes>1?48000:0,step=planes===4?17:85
  if(![w,h,dw,dh].every(n=>Number.isInteger(n)&&n>0)||dw>w||dh>h||b.length!==stride*h*planes)
    throw new RangeError('Invalid preview size')
  const level=(x:number,y:number)=>{
    const i=y*stride+(x>>3),mask=128>>(x&7)
    const coarse=(b[i]&mask?2:0)+(b[i+second]&mask?1:0)
    return planes===4?coarse*4+(b[i+96000]&mask?2:0)+(b[i+144000]&mask?1:0):coarse
  }
  const gray=new Uint8ClampedArray(dw*dh)
  if(w===dw&&h===dh){
    for(let y=0;y<h;y++)for(let x=0;x<w;x++)
      gray[y*w+x]=step*level(x,y)
    return gray
  }
  for(let y=0;y<dh;y++)for(let x=0;x<dw;x++){
    const top=y*h,bottom=top+h,left=x*w,right=left+w
    let white=0
    for(let row=Math.floor(top/dh);row*dh<bottom;row++){
      const weight=Math.min(bottom,(row+1)*dh)-Math.max(top,row*dh)
      for(let col=Math.floor(left/dw);col*dw<right;col++)
        white+=level(col,row)*weight*(Math.min(right,(col+1)*dw)-Math.max(left,col*dw))
    }
    gray[y*dw+x]=Math.round(step*white/(w*h))
  }
  return gray
}

export function drawBits(canvas:HTMLCanvasElement,b:Uint8Array,w:number,h:number,dw=w,dh=h){
  const gray=previewLuma(b,w,h,dw,dh)
  const ctx=canvas.getContext('2d')!;canvas.width=dw;canvas.height=dh
  const image=ctx.createImageData(dw,dh)
  for(let j=0;j<gray.length;j++){
    const i=j*4
    image.data[i]=image.data[i+1]=image.data[i+2]=gray[j]
    image.data[i+3]=255
  }
  ctx.putImageData(image,0,0)
}
export function humanSize(n:number){
  return n<1024?n+' B':n<1048576?(n/1024).toFixed(1)+' KiB':(n/1048576).toFixed(2)+' MiB'
}

export function modelLabels(b:Uint8Array){
  const labels:string[]=[]
  for(let i=0;i<4;i++){
    const bytes=b.slice(8+i*32,40+i*32)
    if(i>=b[4]){check(!bytes.some(Boolean),'保留的模型名称字段应为空');continue}
    const end=bytes.indexOf(0)
    check(end>0&&!bytes.subarray(end).some(Boolean),'模型名称未正确结束')
    const title=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(bytes.subarray(0,end))
    check(title===title.trim()&&/^[ -~\u4e00-\u9fff]{1,10}$/.test(title)&&!labels.includes(title),'模型标签无效或重复')
    labels.push(title)
  }
  return labels
}
