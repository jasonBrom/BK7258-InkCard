// Usage: node tools/badge-delta.mjs path/to/INK_FRAMES [new-file.png]
// Report digital changes only. A controller has no optical feedback.
import {readFileSync,writeFileSync} from 'node:fs'
import {join} from 'node:path'
import {crc32,deflateSync} from 'node:zlib'
import {deepEqual,strictEqual} from 'node:assert'

const [source,image]=process.argv.slice(2)
if(!source)throw Error('Supply the directory produced by tests/test_ui.c with INK_FRAMES.')
const x=248,y=140,w=216,h=72,scale=3
function badge(name){
  const frame=readFileSync(join(source,name+'.raw'))
  strictEqual(frame.length,48000,'expected a 480 × 800 one-bit screen')
  return Uint8Array.from({length:w*h},(_,i)=>{
    const bit=(y+Math.floor(i/w))*480+x+i%w
    return (frame[bit>>3]>>(7-(bit&7)))&1
  })
}
const a=badge('desk_151'),b=badge('desk_138'),c=badge('desk_138_next')
deepEqual(b,c,'the unchanged 138 badge must not redraw on a neighbour update')
const counts=[0,0,0,0]
for(let i=0;i<a.length;i++)counts[a[i]*2+b[i]]++
console.log({x,y,w,h,blackToBlack:counts[0],blackToWhite:counts[1],whiteToBlack:counts[2],
  whiteToWhite:counts[3],flips:counts[1]+counts[2],nextFlips:0})

if(image){
  // Enlarge by exactly three, no interpolation. Each row starts with PNG filter 0.
  const span=w*scale,width=span*2+24,height=h*scale,pitch=1+width/8
  const rows=Buffer.alloc(pitch*height,255)
  for(let j=0;j<height;j++){
    rows[j*pitch]=0
    for(let i=0;i<span;i++)for(const [src,offset] of [[a,0],[b,span+24]]){
      if(!src[Math.floor(j/scale)*w+Math.floor(i/scale)])
        rows[j*pitch+1+((i+offset)>>3)]&=~(128>>((i+offset)&7))
    }
  }
  function u32(n){const v=Buffer.alloc(4);v.writeUInt32BE(n);return v}
  function chunk(key,data){
    const body=Buffer.concat([Buffer.from(key),data])
    return Buffer.concat([u32(data.length),body,u32(crc32(body))])
  }
  writeFileSync(image,Buffer.concat([Buffer.from('89504e470d0a1a0a','hex'),
    chunk('IHDR',Buffer.concat([u32(width),u32(height),Buffer.from([1,0,0,0,0])])),
    chunk('IDAT',deflateSync(rows)),chunk('IEND',Buffer.alloc(0))]),{flag:'wx'})
}
