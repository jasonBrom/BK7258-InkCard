import test from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { join } from 'node:path'
import { inflateSync } from 'node:zlib'
import { project, measure, refine, csvText, locate, oldInk } from './print_view.meter.mjs'

// Only the single, unfiltered grayscale IDAT written by render-frames.mjs.
function frame(name,series='426') {
  const buf = readFileSync(new URL('../docs/assets/print/'+series+'/'+name+'.png',import.meta.url))
  const w = 480, h = 800, depth = buf[24]
  assert.deepEqual([buf.readUInt32BE(16),buf.readUInt32BE(20),buf[25]],[w,h,0])
  assert.ok(depth === 1 || depth === 2 || depth === 4)
  assert.equal(buf.toString('ascii',37,41),'IDAT')
  const rows = inflateSync(buf.subarray(41,41+buf.readUInt32BE(33)))
  const pitch = 1+w*depth/8, mask = (1<<depth)-1
  assert.equal(rows.length,h*pitch)
  const data = new Uint8Array(w*h*4).fill(255)
  for (let y = 0; y < h; ++y) {
    assert.equal(rows[y*pitch],0)
    for (let x = 0; x < w; ++x) {
      const value = (rows[1+y*pitch+((x*depth)>>3)] >> (8-depth-(x*depth%8))) & mask
      const i = 4*(y*w+x)
      data[i] = data[i+1] = data[i+2] = value*255/mask
    }
  }
  return {data,width:w,height:h}
}

test('AP frames agree with the 16 target patches in both directions', () => {
  const {entries,rising,falling,spread} = measure(frame('levels16'))
  assert.deepEqual([rising,falling,spread],[15,0,0])
  entries.forEach(({first,second},i) => assert.deepEqual([first,second],[17*i,17*i]))
  for (const demo of [true,false]) {
    const csv = csvText(entries,demo).trim().split('\r\n')
    assert.equal(csv.length,17)
    assert.ok(csv[1].startsWith((demo?'reference':'photo')+',0,0,0.00,0.00,'))
    assert.ok(csv[16].endsWith(',up'))
  }
})

test('AP four-tone file cannot pass as a 16-tone print', () => {
  const result = measure(frame('levels4'))
  assert.equal(result.rising,3)
  assert.equal(result.falling,0)
  assert.equal(result.spread,0)
})

test('perspective maps all corners and the intersection of the diagonals', () => {
  const corners = [[100,80],[460,80],[520,760],[40,760]]
  const p = project(corners)
  for (const [i,[x,y]] of [[24.5,24.5],[456.5,24.5],[456.5,776.5],[24.5,776.5],[240.5,400.5]].entries()) {
    const [a,b] = p(x,y), [tx,ty] = corners[i] ?? [280,80+680*3/7]
    assert.ok(Math.hypot(a-tx,b-ty) < 1e-6)
  }
})

test('local references remove horizontal lighting falloff, noisy steps remain uncertain', () => {
  const image = frame('levels16')
  const {data} = image
  for (let x = 0; x < 480; x++) {
    for (let y = 0; y < 800; y++) {
      const i = 4*(480*y+x)
      const v = 23+Math.round(data[i]*(.5+x/1500))
      data[i] = data[i+1] = data[i+2] = v
    }
  }
  const result = measure(image)
  assert.equal(result.rising,15)
  assert.ok(result.spread < 3)
  for (let x = 24+6*27; x < 24+7*27; ++x) {
    for (let y = 190; y < 266; ++y) {
      const i = 4*(480*y+x)
      const v = (x%3-1)*18
      for (let j = i; j < i+3; ++j) data[j] += v
    }
  }
  assert.equal(measure(image).rising,13)
  for (let y = 190; y < 266; ++y) data.fill(255,4*(480*y+186),4*(480*y+213))
  assert.equal(measure(image).falling,1)
})

test('a single compression block cannot shift a whole reference column', () => {
  const image = frame('levels16')
  const x=37+6*27
  for (let y=275; y<286; ++y) {
    for (let k=x-4; k<x+4; ++k) {
      const i=4*(480*y+k)
      image.data[i]=image.data[i+1]=image.data[i+2]=24
    }
  }
  const result = measure(image)
  assert.equal(result.rising,15)
  assert.equal(result.entries[6].first,102)
  assert.equal(result.entries[9].second,153)
})

test('reject wrong corner order, off-image targets, other pages and flat photographs', () => {
  const image = frame('levels16')
  assert.throws(() => project([]))
  assert.throws(() => project([[0,0],[100,0],[100,0],[0,150]]))
  assert.throws(() => project([[0,0],[100,0],[0,100],[100,100]]))
  assert.throws(() => measure(image,[[220,0],[800,0],[800,800],[220,800]]))
  assert.throws(() => measure(frame('lighthouse16')))
  image.data.fill(255)
  assert.throws(() => measure(image))
})

test('snap rough taps to the four marks without depending on the 16 tones', () => {
  for (const name of ['levels4','levels16','levels_soft4']) {
    const image = frame(name)
    const rough = [[15,33],[442,13],[474,771],[41,758]]
    const {matched,fitted} = refine(image,rough)
    assert.equal(matched,4)
    assert.deepEqual(measure(image,fitted),measure(image))
    image.data.fill(240)
    assert.deepEqual(refine(image,rough),{matched:0,fitted:rough})
  }
})

test('locate the card from its marks without assuming the number of visible steps', () => {
  for (const name of ['levels4','levels16','levels_soft4']) {
    const image = frame(name)
    const corners = locate(image)
    assert.ok(corners)
    assert.deepEqual(measure(image,corners),measure(image))
  }
  for (const name of ['lighthouse16','info16','print16'])
    assert.equal(locate(frame(name)),null)
})

test('a partly covered target or two complete cards require manual selection', () => {
  const {data,width,height} = frame('levels16')
  const both = new Uint8Array(data.length*2)
  for (let y=0; y<height; ++y) {
    const row=data.subarray(y*width*4,(y+1)*width*4)
    for (const j of [0,1]) both.set(row,(2*y+j)*width*4)
  }
  assert.equal(locate({data:both,width:width*2,height}),null)
  for (let y=0; y<40; ++y) data.fill(255,y*width*4,(y*width+40)*4)
  assert.equal(locate({data,width,height}),null)
  // The remaining 3 marks can still refine the user's 4 manual taps.
  const corners = [[24,25],[451,28],[454,770],[23,769]]
  const {matched,fitted} = refine({data,width,height},corners)
  assert.equal(matched,3)
  assert.equal(measure({data,width,height},fitted).rising,15)
})

test('sideways card with perspective, sensor noise and uneven light', () => {
  const src = frame('levels16')
  const width=968, height=604, data=new Uint8ClampedArray(4*width*height).fill(255)
  // Inverse of (x,y) -> (875-y/k,62+x/k), k=1+x/3100-y/16000.
  let seed=157
  for (let y=0; y<height; ++y) {
    for (let x=0; x<width; ++x) {
      const v=874.5-x, u=y-61.5, k=1/(1-u/3100+v/16000)
      const sx=Math.floor(u*k),sy=Math.floor(v*k)
      const luminance=sx>=0 && sx<480 && sy>=0 && sy<800 ? src.data[4*(sy*480+sx)] : 75
      seed=(Math.imul(seed,1664525)+1013904223)>>>0
      const light=31+luminance*(.43+.2*x/width+.08*y/height)+(seed>>>29)
      const p=4*(y*width+x)
      data[p]=data[p+1]=data[p+2]=light
    }
  }
  const image={width,height,data}
  const marks=locate(image)
  assert.ok(marks)
  const {rising,falling,spread}=measure(image,marks)
  assert.equal(rising,15)
  assert.equal(falling,0)
  assert.ok(spread<15)
  assert.ok(marks[0][0]>840 && marks[0][1]<90)
})

// When called by check-photo/check.py, compare every decoded PNG pixel
// against fresh AP output. No photographic assets or optional PNG library.
if (process.env.INK_PROOF_DIR) {
  test('downloadable test card goes through the real AP rasterizer', () => {
    for (const [name,raw,start,count] of [
      ['levels4','levels.gray',0,2], ['levels_soft4','levels.gray',2,2],
      ['levels16','levels.deep',0,4], ['center16','center.deep',0,4],
    ]) {
      const bytes = readFileSync(join(process.env.INK_PROOF_DIR,raw))
      assert.equal(bytes.length,192000)
      const {data} = frame(name)
      for (let i = 0; i < 384000; ++i) {
        let v = 0
        for (let p = start; p < start+count; ++p)
          v = 2*v + ((bytes[p*48000+(i>>3)] >> (7-i%8)) & 1)
        if (data[4*i] !== v*255/((1<<count)-1)) assert.fail(name+' differs at pixel '+i)
      }
    }
  })
}

test('four subpixel samples improve arc and line coverage at both polarities', t => {
  // Independently integrate the geometry at 32 x 32 positions. Use physical
  // drawing coordinates, not the source generator's quarter-pixel arithmetic.
  const centre = frame('center16').data, quarter = frame('levels16').data
  const count = 32, samples = count*count
  let edges = 0, missed = 0, singleError = 0, quarterError = 0
  for (let y = 0; y < 216; ++y) for (let x = 0; x < 216; ++x) {
    let black = 0
    for (let j = 0; j < count; ++j) for (let k = 0; k < count; ++k) {
      const u = x-108+(k+.5)/count, v = y-108+(j+.5)/count
      const r = Math.sqrt(u*u+v*v)
      if (r < 3.75 || Math.abs(r-15)<2 || Math.abs(r-32)<1.5 || Math.abs(r-51)<1 ||
          Math.abs(r-70)<.5 || Math.abs(r-88)<.5 ||
          (r < 96.5 && (Math.abs(3*v-u)<1.5 || Math.abs(u+v)<.75 || Math.abs(5*u-v)<2.5)))
        black++
    }
    for (const negative of [0,1]) {
      const i = 4*((518+y)*480 + 24+x+negative*216)
      const target = 255*(negative ? black : samples-black)/samples
      if (black === 0 || black === samples) {
        if (quarter[i] !== target) ++missed
      } else {
        ++edges
        singleError += (centre[i]-target)**2
        quarterError += (quarter[i]-target)**2
      }
    }
  }
  const single = Math.sqrt(singleError/edges), four = Math.sqrt(quarterError/edges)
  t.diagnostic('Digital edge RMS, '+edges+' pixels, centre '+single.toFixed(3)+
    ', 2x2 '+four.toFixed(3)+', changed flats '+missed)
  assert.ok(edges > 9000 && four < 25 && four < .55*single)
  assert.ok(missed < .001*(2*216*216-edges))
})

test('chooser and both 16-level modes keep book art aligned and identical', () => {
  const a=frame('shelf16_prompt','427'),b=frame('shelf16_clean','427')
  const fast=frame('lighthouse16','427'),clean=frame('lighthouse16clean','427')
  const rows=(im,lo,hi)=>im.data.subarray(480*4*lo,480*4*hi)
  assert.deepEqual(rows(a,140,565),rows(b,140,565))
  assert.notDeepEqual(rows(a,570,619),rows(b,570,619))
  assert.deepEqual(rows(fast,140,565),rows(clean,140,565))
  assert.notDeepEqual(rows(fast,740,791),rows(clean,740,791))
})

test('align old chooser lettering with the card ramp, distinguish polarity from row or column shading', t => {
  const old=frame('gray16_prompt','427')
  for(const name of ['levels4','levels16','levels_soft4']){
    const result=oldInk(frame(name),old)
    assert.equal(result.direction,0)
    for(const side of [result.left,result.right]){
      assert.ok(Math.abs(side.shift)<side.floor)
      if(name==='levels16')assert.ok(Math.abs(side.shift)<.2)
    }
  }
  const photo=(delta,dx=0,end=480)=>{
    const a=frame('levels16')
    for(let y=0;y<800;y++)for(let x=0;x<480;x++){
      const i=4*(480*y+x)
      const dark=x<end && x>=dx && !old.data[i-4*dx]
      const v=32+.67*a.data[i]+.013*y+.012*x+(x%9===0?5:0)+(y%4===0?4:0)-(dark ? .67*delta : 0)
      a.data.fill(Math.round(v),i,i+3)
    }
    return a
  }
  for(const delta of [0,1,-1,4,-5,14,-12]){
    const result=oldInk(photo(delta),old)
    assert.equal(result.direction,Math.abs(delta)<2?0:Math.sign(delta))
    for(const side of [result.left,result.right])assert.ok(Math.abs(side.shift-delta)<.6)
  }
  assert.equal(oldInk(photo(20,8),old).direction,0)
  assert.equal(oldInk(photo(20,0,240),old).direction,0)
  const sample=photo(8)
  const points=locate(sample)
  assert.ok(points)
  const result=oldInk(sample,old,points)
  assert.equal(result.direction,1)
  t.diagnostic('Injected 8/255, left '+result.left.shift.toFixed(2)+', right '+result.right.shift.toFixed(2))
  assert.throws(()=>oldInk(sample,old,[[0,0],[225,0],[225,400],[0,400]]))
  assert.throws(()=>oldInk(sample,frame('levels16')))
  sample.data.fill(255)
  assert.throws(()=>oldInk(sample,old))
})

test('old glyph check on an oblique camera frame under a light gradient', t => {
  const previous=frame('gray16_prompt','427')
  const src=frame('levels16')
  const width=1040,height=1630
  const data=new Uint8ClampedArray(width*height*4).fill(255)
  const image={data,width,height}
  for(const delta of [0,12,-12]){
    let seed=728
    for(let y=0;y<height;++y)for(let x=0;x<width;++x){
      const u=(x-72.5)/1.85,v=(y-61.5)/1.85,k=1/(1-u/8100+v/12500)
      const sx=Math.floor(u*k),sy=Math.floor(v*k)
      const p=4*(sy*480+sx)
      const light=sx<0||sx>=480||sy<0||sy>=800 ? 85 :
        src.data[p]-(previous.data[p]===0?delta:0)
      seed=(Math.imul(seed,1664525)+1013904223)>>>0
      const i=4*(y*width+x)
      const value=30+light*(.48+.12*x/width+.14*y/height)+(seed>>>29)
      data[i]=data[i+1]=data[i+2]=value
    }
    const marks=locate(image)
    assert.ok(marks)
    const ramp=measure(image,marks)
    // The old text can overlap the black reference strip. In this
    // fixture that hides three increments despite a monotone target.
    assert.equal(ramp.rising,delta>0?12:15)
    assert.equal(ramp.falling,0)
    const {left,right,direction}=oldInk(image,previous,marks)
    t.diagnostic('Camera projection '+delta+' / '+left.shift.toFixed(1)+' / '+right.shift.toFixed(1))
    assert.equal(direction,Math.sign(delta))
    for(const part of [left,right])assert.ok(Math.abs(part.shift-delta)<1.5)
  }
})

test('the chooser leaves the next cover white and preserves the meter reference', t => {
  const frames = [
    ['shelf16_prompt', 48, 153, 384, 400],
    ['info16_prompt', 99, 157, 282, 260],
  ]
  for (const [name, x0, y0, width, height] of frames) {
    const count = im => {
      let n = 0
      for (let y=y0; y<y0+height; ++y)
        for (let x=x0; x<x0+width; ++x) if (im.data[4*(480*y+x)]!==255) ++n
      return n
    }
    const before = count(frame(name,'427')), after = count(frame(name,'428'))
    t.diagnostic(name+' · nonwhite pixels '+before+' → '+after)
    assert.ok(before > 10000)
    assert.equal(after,0)
    if (name==='shelf16_prompt') assert.equal(count(frame('shelf16_clean','428')),0)
  }
  const rows = (im,lo,hi) => im.data.subarray(480*4*lo,480*4*hi)
  const fast=frame('lighthouse16','427'), deep=frame('lighthouse16clean','428')
  assert.deepEqual(rows(fast,140,565),rows(deep,140,565))
  assert.notDeepEqual(rows(fast,740,791),rows(deep,740,791))
  const previous=frame('gray16_prompt','428')
  assert.deepEqual(rows(previous,442,495),rows(frame('gray16_prompt','427'),442,495))
  assert.equal(oldInk(frame('levels16'),previous).direction,0)
})

test('the single factory baseline is exactly bit 3 of every 16-level destination', () => {
  const base=frame('lighthouse16base_msb','429'), end=frame('lighthouse16base','429')
  const old=frame('lighthouse16','427')
  const levels=new Set()
  for(let k=0;k<end.data.length;k+=4) {
    const shade=end.data[k]
    levels.add(shade)
    assert.equal(base.data[k],shade>=128?255:0)
    if(k>=140*480*4 && k<565*480*4)assert.equal(shade,old.data[k])
  }
  assert.equal(levels.size,16)
  const range=(img,y0,y1)=>img.data.subarray(y0*480*4,y1*480*4)
  for(const [name,a,b] of [['shelf16_base',150,555],['shelf16_prompt',150,555],['info16_prompt',155,421]]) {
    const former=frame(name.replace('_base','_clean'),'428')
    assert.deepEqual(range(frame(name,'429'),a,b),range(former,a,b))
  }
  assert.deepEqual(range(frame('gray16_prompt','429'),442,495),range(frame('gray16_prompt','428'),442,495))
  assert.equal(oldInk(frame('levels16'),frame('gray16_prompt','429')).direction,0)
})

test('the 4.0.30 underlay cannot imprint the lettering in the test ramp', t => {
  const chooser=frame('gray16_base','430')
  const band=im=>im.data.subarray(442*480*4,495*480*4)
  assert.deepEqual(band(chooser),band(frame('gray16_prompt','429')))
  assert.notDeepEqual(chooser.data,frame('gray16_prompt','429').data)
  const card=frame('levels16')
  // This is the region sampled by oldInk, including its displaced controls.
  // No glyph can be present on the intermediate black/white frame here.
  for(let y=442;y<=494;++y)for(let x=57;x<=422;++x)
    assert.equal(card.data[(y*480+x)*4]>=128,x>=240)
  function residual(delta, offset=0, half=false) {
    const a=frame('levels16')
    for(let y=442;y<=494;++y)for(let x=57;x<=422;++x) {
      const i=4*(y*480+x)
      const glyph=!chooser.data[i-4*offset]&&(!half||x<240)
      // A visible step left behind by the underlay and row/column shading.
      const v=card.data[i]+(x<240?-4:4)+(x%5)-(y%4)-(glyph?delta:0)
      a.data.fill(v,i,i+3)
    }
    return oldInk(a,chooser)
  }
  for(const delta of [0,-8,8]) {
    const z=residual(delta)
    assert.equal(z.direction,Math.sign(delta))
    for(const side of [z.left,z.right])assert.ok(Math.abs(side.shift-delta)<.2)
    t.diagnostic('Underlay, inserted '+delta+', measured '+z.left.shift.toFixed(2)+' / '+z.right.shift.toFixed(2))
  }
  assert.equal(residual(8,8).direction,0)
  assert.equal(residual(8,0,true).direction,0)
})

test('five positions keep every black pixel and the overlap uses their intersection', () => {
  const all=frame('desk_fixed','429'), base=frame('desk_pos0','429')
  const overlap=new Uint8Array(480*800)
  for(const [j,[dx,dy]] of [[0,0],[-1,2],[2,1],[1,-2],[-2,-1]].entries()){
    const page=frame('desk_pos'+j,'429')
    let black=0
    for(let y=0;y<800;y++)for(let x=0;x<480;x++){
      const sx=x-dx,sy=y-dy,k=y*480+x
      const expected=sx<0||sy<0||sx>=480||sy>=800?255:base.data[4*(sy*480+sx)]
      assert.equal(page.data[4*k],expected)
      overlap[k]|=expected
      if(!expected)black++
    }
    assert.equal(black,35478)
  }
  for(let k=0;k<overlap.length;k++)assert.equal(overlap[k],all.data[4*k])
  assert.equal(overlap.reduce((n,b)=>n+(b===0),0),6531)
})
