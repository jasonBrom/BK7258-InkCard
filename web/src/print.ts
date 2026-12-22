import {check,crc32,put,u16,u32} from './protocol'

// The order of both menus is part of the 4.0.5 wire format.
export const styles=['满屏','留白','题签','负片'] as const
export const papers=['随文件','细腻扩散','有序网点','柔和颗粒','黑白线稿'] as const
export const methods=['dither','bayer','atkinson','solid'] as const
export type Method=typeof methods[number]
export type Bitmap={w:number,h:number,pixels:Uint8Array,tones?:Uint8Array,method?:Method}
const matrix=[0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5]
export const PACKED=192016

function adjust(v:number,percent:number){
  // Work in percentage points. Binary 1.10 × -115 can land just below
  // a half-step. Integer percentages agree with the phone and CLI.
  return Math.max(0,Math.min(255,128+Math.round((v-128)*percent/100)))
}
// Flatten transparent pixels against paper. Integer Rec.709 weights and
// rounding are also used by the Android photo editor.
export function luminance(rgba:Uint8ClampedArray,contrast=1){
  check(rgba.length%4===0&&Number.isFinite(contrast)&&contrast>=0&&contrast<=4,'无效的相片或对比度')
  const v=new Uint8Array(rgba.length/4),percent=Math.round(contrast*100)
  for(let i=0,j=0;i<rgba.length;i+=4,j++){
    const y=(54*rgba[i]+183*rgba[i+1]+19*rgba[i+2]+128)>>>8
    const l=255-Math.floor(((255-y)*rgba[i+3]+127)/255)
    v[j]=adjust(l,percent)
  }
  return v
}

// Match photo_raster.h row order, guard cells and division toward zero.
// In each output byte the leftmost pixel is the MSB, white = 1.
export function raster(luma:Uint8Array,w:number,h:number,method:Method){
  check(Number.isInteger(w)&&Number.isInteger(h)&&w>0&&h>0&&w<=480&&h<=800&&luma.length===w*h,'像素缓冲区尺寸错误')
  check(methods.includes(method),'不支持的黑白转换方式')
  const pitch=(w+7)>>>3, bits=new Uint8Array(pitch*h).fill(255)
  const row=[new Int16Array(w+4),new Int16Array(w+4),new Int16Array(w+4)]
  const flow=method==='dither'||method==='atkinson'
  for(let y=0;y<h;y++){
    const line=row[y%3], next=row[(y+1)%3], last=row[(y+2)%3], step=flow&&(y&1)?-1:1
    for(let j=0;j<w;j++){
      const x=step>0?j:w-j-1,k=x+2
      const v=luma[y*w+x]+Math.trunc(line[k]/16)
      const pivot=method==='bayer'?8+16*matrix[(y%4)*4+x%4]:128
      if(v<pivot)bits[y*pitch+(x>>3)]&=~(128>>(x&7))
      if(!flow)continue
      const e=v-(v>=128?255:0)
      if(method==='dither'){
        line[k+step]+=7*e
        next[k-step]+=3*e;next[k]+=5*e;next[k+step]+=e
      }else{
        line[k+step]+=2*e;line[k+2*step]+=2*e
        next[k-step]+=2*e;next[k]+=2*e;next[k+step]+=2*e
        last[k]+=2*e
      }
    }
    line.fill(0)
  }
  return bits
}

export function validPhoto(b:Uint8Array){
  const packed=b[3]===52
  check(b[0]===66&&b[1]===75&&b[2]===71&&(packed?b.length===PACKED:b[3]===49&&b.length===48012)
    &&u16(b,4)===480&&u16(b,6)===800,'需要 480 × 800 的 BKG1 或 BKG4 图像')
  check(!packed||(b[12]>=1&&b[12]<=4&&!b[13]&&!b[14]&&!b[15]),'BKG4 的转换参数无效')
  check(crc32(b.subarray(12))===u32(b,8),'图像校验失败')
  return packed
}
export function makePrint(luma:Uint8Array,method:Method){
  check(luma.length===480*800&&methods.includes(method),'BKG4 需要 480 × 800 的亮度数据')
  const b=new Uint8Array(PACKED)
  b.set([66,75,71,52,224,1,32,3])
  b[12]=1+methods.indexOf(method)
  for(let i=0;i<luma.length;i+=2)b[16+(i>>1)]=(Math.round(luma[i]/17)<<4)|Math.round(luma[i+1]/17)
  put(b,8,crc32(b.subarray(12)))
  return b
}
// Re-render from the retained master on each adjustment. Applying contrast
// repeatedly to the previous preview would lose shadows on every switch.
export function reprint(source:Bitmap,contrast:number,method:Method,packed:boolean):Bitmap{
  if(!source.tones)return source
  check(Number.isFinite(contrast)&&contrast>=.5&&contrast<=2,'对比度范围为 50% 至 200%')
  const percent=Math.round(contrast*100)
  const tones=percent===100?source.tones:source.tones.map(v=>adjust(v,percent))
  if(packed)return readPrint(makePrint(tones,method))
  return {w:480,h:800,pixels:raster(tones,480,800,method),tones}
}

export function readPrint(b:Uint8Array,override?:Method):Bitmap{
  if(!validPhoto(b))return {w:480,h:800,pixels:b.slice(12)}
  const tones=new Uint8Array(480*800),method=override??methods[b[12]-1]
  for(let j=16,i=0;j<b.length;j++){
    tones[i++]=(b[j]>>>4)*17
    tones[i++]=(b[j]&15)*17
  }
  return {w:480,h:800,tones,method,pixels:raster(tones,480,800,method)}
}
