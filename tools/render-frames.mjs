// Encode the test runner's 480 × 800 1/2/4-bit framebuffers directly as PNG.
// No fonts or UI drawing in this tool. The pixels are firmware output.
import fs from 'node:fs'
import path from 'node:path'
import zlib from 'node:zlib'
const [src,dst,...names]=process.argv.slice(2)
if (!src||!dst) throw Error('Usage: node tools/render-frames.mjs FRAMES OUTPUT [NAME ...]')
fs.mkdirSync(dst,{recursive:true})
function u32(n) { const b=Buffer.alloc(4); b.writeUInt32BE(n>>>0);return b }
function chunk(id,bytes) {
 const payload=Buffer.concat([Buffer.from(id),bytes])
 return Buffer.concat([u32(bytes.length),payload,u32(zlib.crc32(payload))])
}
const files=names.length?names:fs.readdirSync(src).filter(f=>/\.(raw|g4|g16)$/.test(f))
for (const name of files) {
 const file=name.replace(/\.(raw|g4|g16)$/,'')
 const suffix=name.slice(file.length) ||
    ['.raw','.g4','.g16'].find(ext=>fs.existsSync(path.join(src,file+ext)))
 if(!suffix)throw Error('Missing frame '+file)
 const input=fs.readFileSync(path.join(src,file+suffix))
 const depth=suffix==='.raw'?1:suffix==='.g4'?2:4, stride=60*depth
 if(input.length!==800*stride) throw Error(file+' is not a 480×800 frame')
 const view=Buffer.alloc((stride+1)*800)
 for(let y=0;y<800;y++){
  const row=y*(stride+1)+1
  if(depth===1)input.copy(view,row,y*60,y*60+60)
  else for(let x=0;x<480;x++){
   const i=y*60+(x>>3),bit=7-(x&7)
   let value=0
   for(let p=0;p<depth;p++)value=(value<<1)|((input[p*48000+i]>>bit)&1)
   view[row+((x*depth)>>3)]|=value<<(8-depth-((x*depth)&7))
  }
 }
 fs.writeFileSync(path.join(dst,file+'.png'),Buffer.concat([
  Buffer.from('89504e470d0a1a0a','hex'),
  chunk('IHDR',Buffer.concat([u32(480),u32(800),Buffer.from([depth,0,0,0,0])])),
  chunk('IDAT',zlib.deflateSync(view)),chunk('IEND',Buffer.alloc(0))]))
}
