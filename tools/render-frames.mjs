// Encode the test runner's 480 × 800 1-bit framebuffers directly as PNG.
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
for (const file of names.length?names:fs.readdirSync(src).filter(f=>f.endsWith('.raw')).map(f=>f.slice(0,-4))) {
 const input=fs.readFileSync(path.join(src,file+'.raw'))
 if(input.length!==48000) throw Error(file+' is not 480×800')
 const view=Buffer.alloc(61*800)
 for(let i=0;i<800;i++) input.copy(view,i*61+1,i*60,i*60+60)
 fs.writeFileSync(path.join(dst,file+'.png'),Buffer.concat([
  Buffer.from('89504e470d0a1a0a','hex'),
  chunk('IHDR',Buffer.concat([u32(480),u32(800),Buffer.from([1,0,0,0,0])])),
  chunk('IDAT',zlib.deflateSync(view)),chunk('IEND',Buffer.alloc(0))]))
}
