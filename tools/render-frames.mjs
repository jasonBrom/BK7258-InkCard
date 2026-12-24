// Encode the test runner's 480 × 800 1/2-bit framebuffers directly as PNG.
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
const files=names.length?names:fs.readdirSync(src).filter(f=>/\.(raw|g4)$/.test(f))
for (const name of files) {
 const file=name.replace(/\.(raw|g4)$/,'')
 const gray=name.endsWith('.g4') || (name===file && !fs.existsSync(path.join(src,file+'.raw')))
 const input=fs.readFileSync(path.join(src,file+(gray?'.g4':'.raw')))
 const depth=gray?2:1, stride=60*depth
 if(input.length!==800*stride) throw Error(file+' is not a 480×800 frame')
 const view=Buffer.alloc((stride+1)*800)
 for(let y=0;y<800;y++){
  const row=y*(stride+1)+1
  if(!gray)input.copy(view,row,y*60,y*60+60)
  else for(let x=0;x<480;x++){
   const i=y*60+(x>>3),bit=7-(x&7)
   const level=(((input[i]>>bit)&1)<<1)|((input[48000+i]>>bit)&1)
   view[row+(x>>2)]|=level<<(6-2*(x&3))
  }
 }
 fs.writeFileSync(path.join(dst,file+'.png'),Buffer.concat([
  Buffer.from('89504e470d0a1a0a','hex'),
  chunk('IHDR',Buffer.concat([u32(480),u32(800),Buffer.from([depth,0,0,0,0])])),
  chunk('IDAT',zlib.deflateSync(view)),chunk('IEND',Buffer.alloc(0))]))
}
