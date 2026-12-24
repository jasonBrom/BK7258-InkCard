// Run through check.py so the three renderers receive the same input.
import assert from 'node:assert/strict'
import {readFileSync,closeSync,openSync,writeFileSync,writeSync} from 'node:fs'
import {join} from 'node:path'
import {luminance,quarters,readPrint,reprint,makePrint,methods,raster,grayProof} from '../../web/src/print.ts'

const dir=process.argv[2]
const img=readFileSync(join(dir,'IMG001.BIN'))
const initial=readPrint(img)
const master=new Uint8Array(readFileSync(join(dir,'source.luma')))
assert.ok(img.equals(makePrint(master,'dither')))
writeFileSync(join(dir,'web.fixed'),raster(master,480,800,'dither'))
const rgba=new Uint8ClampedArray(readFileSync(join(dir,'input.rgba')))
const values:Uint8Array[]=[]
const raw=openSync(join(dir,'web.bkg'),'w')
const out=openSync(join(dir,'web.mono'),'w')
const gray=openSync(join(dir,'web.gray'),'w')
const deep=openSync(join(dir,'web.deep'),'w')
const small=openSync(join(dir,'web.super'),'w')
try {
  for(let contrast=50;contrast<=200;contrast+=5){
    values.push(luminance(rgba,contrast/100))
    assert.equal(writeSync(small,quarters(rgba,128,136,contrast/100)),128*136)
    for(const method of methods){
      const dst=reprint(initial,contrast/100,method,true)
      const packed=makePrint(dst.tones!,method)
      if(contrast===100&&method===methods[0])assert.ok(img.equals(packed))
      if(method===methods[0])assert.equal(writeSync(deep,grayProof(dst.tones!,3)),192000)
      if(method===methods[0])for(const level of [1,2])
        assert.equal(writeSync(gray,grayProof(dst.tones!,level)),96000)
      assert.equal(writeSync(out,dst.pixels),48000)
      assert.equal(writeSync(raw,packed),192016)
    }
  }
  assert.ok(img.equals(makePrint(initial.tones!,methods[0])))
  writeFileSync(join(dir,'web.luma'),Buffer.concat(values))
} finally {
  closeSync(raw)
  closeSync(out)
  closeSync(gray)
  closeSync(deep)
  closeSync(small)
}
