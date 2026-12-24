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

// A source large enough to contain four distinct samples per target
// pixel is first laid out on a 2w x 2h sheet. Average in luminance,
// then apply contrast exactly once, before the BKG4 quantizer.
export function quarters(rgba:Uint8ClampedArray,w:number,h:number,contrast=1){
  check(Number.isInteger(w)&&Number.isInteger(h)&&w>0&&h>0&&w<=480&&h<=800&&
    rgba.length===w*h*16&&Number.isFinite(contrast)&&contrast>=0&&contrast<=4,'四倍采样尺寸错误')
  const light=luminance(rgba),out=new Uint8Array(w*h),percent=Math.round(contrast*100)
  for(let y=0;y<h;y++)for(let x=0;x<w;x++){
    const t=4*y*w+2*x,b=t+2*w
    out[y*w+x]=adjust((light[t]+light[t+1]+light[b]+light[b+1]+2)>>2,percent)
  }
  return out
}

// Same tone bands and integer rounding as ink_halftone.h and Halftone.java.
const taps=new Uint8Array([
  9,3,1,4,8,6,1,4,8,6,1,4,6,4,1,4,
  6,7,2,4,7,5,0,4,5,5,1,8,7,7,1,4,
  6,7,2,8,6,3,0,8,5,4,1,13,6,5,0,4,
  7,4,0,4,8,4,0,4,6,5,0,4,6,4,1,28
])

// In each output byte the leftmost pixel is the MSB, white = 1.
export function raster(luma:Uint8Array,w:number,h:number,method:Method){
  return render(luma,w,h,method,0)
}

// Full-bleed BKG4 preview. Use the *unpacked master*, never a previously
// dithered bitmap. The two or four 48,000-byte planes are display-only and in
// gray_raster.h order. The saved file remains BKG4 regardless of preview.
export function grayProof(tones:Uint8Array,mode:number){
  check(tones.length===480*800&&(mode===1||mode===2||mode===3),'需要可调图和灰阶显示模式')
  const light=new Uint8Array(tones)
  for(let i=0;i<light.length;i++){
    const v=tones[i]
    const left=i-i%480,right=left+480
    let lo=i,hi=i,sum=v,n=1
    while(lo>left&&i-lo<8&&Math.abs(v-tones[lo-1])<=17){sum+=tones[--lo];n++}
    while(hi+1<right&&n<17&&Math.abs(v-tones[hi+1])<=17){sum+=tones[++hi];n++}
    while(lo>left&&n<17&&Math.abs(v-tones[lo-1])<=17){sum+=tones[--lo];n++}
    light[i]=Math.round(sum/n)
  }
  return render(light,480,800,'dither',mode)
}
function edge(line:Uint8Array,i:number){
  const c=line[i],dx=Math.abs(line[i-1]-c)>Math.abs(line[i+1]-c)?-1:1
  const a=line[i+dx]
  if(Math.abs(c-a)<96||Math.abs(c-line[i-dx])>38)return c
  const dy=Math.abs(line[i+480]-c)>Math.abs(line[i-480]-c)?480:-480
  const b=line[i+dy]
  if(Math.abs(c-b)<96||Math.abs(c-line[i-dy])>38||(a<c)!==(b<c))return c
  if(Math.abs(line[i+dy-dx]-c)>64&&Math.abs(line[i-dy+dx]-c)>64)return c
  return (6*c+a+b+4)>>3
}
function dot(bits:Uint8Array,index:number,mask:number,v:number){
  if(!(v&2))bits[index]&=~mask
  if(!(v&1))bits[index+48000]&=~mask
}
function render(luma:Uint8Array,w:number,h:number,method:Method,levels:number){
  check(Number.isInteger(w)&&Number.isInteger(h)&&w>0&&h>0&&w<=480&&h<=800&&luma.length===w*h,'像素缓冲区尺寸错误')
  check(methods.includes(method),'不支持的黑白转换方式')
  const pitch=(w+7)>>>3, bits=new Uint8Array(pitch*h*(levels===3?4:levels?2:1)).fill(255)
  const row=[new Int16Array(w+4),new Int16Array(w+4),new Int16Array(w+4)]
  const flow=method==='dither'||method==='atkinson'
  for(let y=0;y<h;y++){
    const line=row[y%3], next=row[(y+1)%3], last=row[(y+2)%3], step=flow&&(y&1)?-1:1
    let phase=Math.imul(0x9e3779b9,y+1)
    for(let j=0;j<w;j++){
      const x=step>0?j:w-j-1,k=x+2
      let c=luma[y*w+x],base=0
      if(levels){
        const v=x&&x+1<w&&y&&y+1<h?edge(luma,y*w+x):c
        if(levels===3){
          const digit=Math.floor((v+8)/17),index=y*pitch+(x>>3),mask=128>>(x&7)
          dot(bits,index,mask,digit>>2)
          dot(bits,index+96000,mask,digit)
          continue
        }
        const r=v%85
        if(levels===1||v!==c||!r){
          dot(bits,y*pitch+(x>>3),128>>(x&7),Math.floor((v+42)/85))
          continue
        }
        base=(v-r)/85
        c=r*3
      }
      if(method==='dither'){
        let black=c===0
        if(c!==0&&c!==255||line[k]!==0){
          const i=(Math.min(c,255-c)>>3)*4,spread=taps[i+3]
          phase^=phase<<13;phase^=phase>>>17;phase^=phase<<5
          const pivot=128-spread+(((phase>>>24)*spread)>>>7)
          const q=16*c+line[k]
          if(c!==0&&c!==255)black=q<16*pivot
          const e=Math.max(-2656,Math.min(2656,q-(black?0:4080)))
          const front=(e*taps[i]+8)>>4,back=(e*taps[i+1]+8)>>4,ahead=(e*taps[i+2]+8)>>4
          line[k+step]+=front
          next[k-step]+=back;next[k]+=e-front-back-ahead;next[k+step]+=ahead
        }
        if(levels)dot(bits,y*pitch+(x>>3),128>>(x&7),base+Number(!black))
        else if(black)bits[y*pitch+(x>>3)]&=~(128>>(x&7))
        continue
      }
      const v=c+Math.trunc(line[k]/16)
      const pivot=method==='bayer'?8+16*matrix[(y%4)*4+x%4]:128
      if(v<pivot)bits[y*pitch+(x>>3)]&=~(128>>(x&7))
      if(!flow)continue
      const e=v-(v>=128?255:0)
      line[k+step]+=2*e;line[k+2*step]+=2*e
      next[k-step]+=2*e;next[k]+=2*e;next[k+step]+=2*e
      last[k]+=2*e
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
  // One master for all modes. Carry sub-level light across each row,
  // keeping the line-art split exact. Existing multiples of 17 round-trip.
  for(let y=0;y<800;y++){
    let carry=((Math.imul(y+1,0x9e3779b9)>>>16)*17)>>>16
    for(let j=0;j<480;j++){
      const i=y*480+((y&1)?479-j:j)
      const v=luma[i],a=v+carry,level=Math.floor(a/17)
      carry=a-level*17
      const q=v>119&&v<136?Math.round(v/17):level
      b[16+(i>>1)]|=q<<((i&1)?0:4)
    }
  }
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

export const grayModes=['黑白','纯四灰','平滑四灰'] as const
// 16 gray is only a preview action. It has no place in the saved menu.
export const proofModes=[...grayModes,'实验 16 灰'] as const
