// Coordinates in gray_card.py, from the upper left pixel boundary.
// The meter works on rendered RGB values. These are not a reflectance or lux measurement.
const anchors = [[24.5,24.5], [456.5,24.5], [456.5,776.5], [24.5,776.5]]
const badPoints = '请按左上、右上、右下、左下的顺序点选四角圆心。'
const noRange = '未能识别中间的黑白条。请检查定位点，或在均匀光线下重新拍摄。'

// Project the flat test card onto the quadrilateral in the camera image.
export function project(corners) {
  if (corners.length !== 4 || !corners.every(p => p.length === 2 && p.every(Number.isFinite)))
    throw Error(badPoints)
  for (let i = 0; i < 4; ++i) {
    const [x,y] = corners[i], [a,b] = corners[(i+1)%4], [c,d] = corners[(i+2)%4]
    if (Math.hypot(a-x, b-y) < 60 || (a-x)*(d-b)-(b-y)*(c-a) < 2000) throw Error(badPoints)
  }
  const [[x0,y0],[x1,y1],[x2,y2],[x3,y3]] = corners
  const dx = x0-x1+x2-x3, dy = y0-y1+y2-y3
  const det = (x1-x2)*(y3-y2)-(x3-x2)*(y1-y2)
  const g = (dx*(y3-y2)-(x3-x2)*dy)/det
  const h = ((x1-x2)*dy-dx*(y1-y2))/det
  return (x,y) => {
    const u = (x-anchors[0][0])/432, v = (y-anchors[0][1])/752
    const w = 1+g*u+h*v
    return [(x0*(1-u-v)+x1*(1+g)*u+x3*(1+h)*v)/w,
            (y0*(1-u-v)+y1*(1+g)*u+y3*(1+h)*v)/w]
  }
}

// A fingertip can miss a small target by more than the height of the
// reference strip. Search only near the selected points. Match all three
// changes in contrast (black centre, gap, black ring, paper) in the local
// coordinate system of the screen. Leave uncertain points alone.
export function refine(image, corners) {
  const {data,width,height} = image
  const map = project(corners)
  let matched = 0
  const fitted = corners.map(([cx,cy],i) => {
    const [u,v] = anchors[i]
    const [rightX,rightY] = map(u+1,v)
    const [downX,downY] = map(u,v+1)
    const a = rightX-cx, b = downX-cx, c = rightY-cy, d = downY-cy
    const offsets = []
    for (let angle = 0; angle < 12; ++angle) {
      const x = Math.cos(angle*Math.PI/6), y = Math.sin(angle*Math.PI/6)
      for (const r of [1.2,5.2,9,13.8])
        offsets.push((a*x+b*y)*r,(c*x+d*y)*r)
    }
    let best = 0, point = [cx,cy]
    function probe(x,y) {
      let score = 0, strong = 0
      const ring = [0,0,0,0]
      for (let n = 0; n < offsets.length; n += 8) {
        for (let j = 0; j < 4; ++j) {
          const px = Math.floor(x+offsets[n+2*j]), py = Math.floor(y+offsets[n+2*j+1])
          if (px < 0 || py < 0 || px >= width || py >= height) return 0
          const p = (py*width+px)*4
          ring[j] = (data[p]+2*data[p+1]+data[p+2])/4
        }
        const contrast = Math.min(ring[1]-ring[0],ring[1]-ring[2],ring[3]-ring[2])
        if (contrast > 18) strong++
        score += contrast
      }
      return strong >= 9 ? score : 0
    }
    for (let y = -24; y <= 24; ++y)
      for (let x = -24; x <= 24; ++x) {
        const px = cx+a*x+b*y, py = cy+c*x+d*y
        const score = probe(px,py)
        if (score > best) { best = score; point = [px,py] }
      }
    if (best === 0) return [cx,cy]
    const [px,py] = point
    // A single best sample is biased by sensor noise. Centre the
    // plateau by averaging near-ties within a two-pixel neighbourhood.
    const nearby = []
    for (let y = -8; y <= 8; ++y) {
      for (let x = -8; x <= 8; ++x) {
        const fx = px+(a*x+b*y)/4, fy = py+(c*x+d*y)/4
        const score = probe(fx,fy)
        if (score > best) best = score
        nearby.push([score,fx,fy])
      }
    }
    let count = 0, sumX = 0, sumY = 0
    for (const [score,fx,fy] of nearby) {
      if (score >= best*.91) { ++count; sumX += fx; sumY += fy }
    }
    ++matched
    return count ? [sumX/count,sumY/count] : point
  })
  return {matched, fitted}
}

// A mark has three black runs (rim, centre, rim) across both axes.
// Find plausible intersections first. Only refine sets of four with
// the expected spacing. On a busy or ambiguous image, ask for taps.
export function locate(image) {
  const {data,width,height} = image
  if (Math.min(width,height)<125 || width*height>9000000 || data.length!==4*width*height) return null
  // Limit scratch space to 3 MB even for a 3000 x 3000 input.
  const stride = width*height > 3000000 ? 2 : 1
  const w = Math.floor(width/stride), h = Math.floor(height/stride)
  const gray = new Uint8Array(w*h)
  for (let y = 0; y < h; ++y) {
    for (let x = 0; x < w; ++x) {
      const p = (y*width+x)*4*stride
      let v = 0
      for (let k = 0; k < stride; ++k) {
        for (let j = 0; j < stride; ++j) {
          const t = p+4*(k*width+j)
          v += data[t]+2*data[t+1]+data[t+2]
        }
      }
      gray[y*w+x] = v/(4*stride*stride)
    }
  }
  const marks = []
  const reach = Math.min(w,h)*.13
  const cross = new Int32Array(6)
  function plausible(a,b,c,d,e,f) {
    const span = f-a
    return span>=8 && span<=reach && d-c>=span*.14 && d-c<=span*.45 &&
      Math.min(b-a,c-b,e-d,f-e)>=span*.075 && Math.max(b-a,c-b,e-d,f-e)<=span*.3 &&
      Math.abs(a+f-c-d)<span*.14 && Math.abs(a+f-b-e)<span*.14
  }
  function vertical(x,y,span,t) {
    if (gray[y*w+x]>=t) return
    for (const dir of [-1,1]) {
      let i = y
      for (let r = 0; r<3; ++r) {
        while (i>=0 && i<h && (gray[i*w+x]<t)===(r!==1)) {
          i += dir
          if (Math.abs(i-y)>span) return
        }
        if (i<0 || i>=h) return
        if (dir===1) cross[3+r]=i
        else cross[2-r]=i+1
      }
    }
    if (!plausible(...cross)) return
    const sy = cross[5]-cross[0]
    if (sy<span*.6 || sy>span*1.7) return
    const cx=x+.5, cy=(cross[0]+cross[5])/2, size=(sy+span)/2
    // Two diagonals keep printed text and halftone patterns from
    // flooding the candidate list. Perspective can shear the other two.
    if (cx<span/2 || cy<sy/2 || cx+span/2>w || cy+sy/2>h) return
    let diagonals=0
    for (let sign=0; sign<4; ++sign) {
      const dx=sign&1?span:-span, dy=sign&2?sy:-sy
      const sample=k=>gray[Math.floor(cy+dy*k)*w+Math.floor(cx+dx*k)]
      if (Math.min(sample(.17),sample(.44)) - Math.max(gray[y*w+x],sample(.29))>18) ++diagonals
    }
    if (diagonals<2) return
    const near = marks.find(p => Math.abs(p.x-cx)<size*.3 && Math.abs(p.y-cy)<size*.3)
    if (near) {
      near.n++
      near.x+=(cx-near.x)/near.n
      near.y+=(cy-near.y)/near.n
      near.size+=(size-near.size)/near.n
    } else marks.push({x:cx,y:cy,size,n:1})
  }
  // Try several cuts because the bright and shaded corners of a
  // single screen may have different black and white points.
  for (const t of [112,160,64,208]) {
    for (let y = 0; y<h; ++y) {
      let dark = false, a=0, b=0, c=0, d=0, e=0
      for (let x=0; x<w; ++x) {
        if ((gray[y*w+x]<t)===dark) continue
        dark=!dark
        if (!dark && a && plausible(a,b,c,d,e,x)) {
          vertical((a+x)>>1,y,x-a,t)
          if (marks.length>100) return null
        }
        a=b; b=c; c=d; d=e; e=x
      }
    }
  }
  const list = marks.filter(p => p.n >= (p.size < 11 ? 1 : Math.max(2,p.size*.07)))
  if (list.length<4 || list.length>12) return null
  // Centre separations on the card are 432 and 752 pixels. Divide
  // by the 22-pixel ring diameter to compare at any magnification.
  const order = []
  function side(a,b) {
    return 2*Math.hypot(a.x-b.x,a.y-b.y)/(a.size+b.size)
  }
  for (const a of list) for (const b of list) {
    const x1=side(a,b)
    if (x1<13 || x1>27) continue
    for (const c of list) {
      const y1=side(b,c)
      if (y1<23 || y1>46 || y1<x1*1.25) continue
      for (const d of list) {
        const y2=side(a,d), x2=side(c,d)
        if (y2<23 || y2>46 || x2<13 || x2>27 || y2<x2*1.25) continue
        const corners=[a,b,c,d].map(p=>[p.x*stride,p.y*stride])
        try { project(corners) } catch { continue }
        order.push(corners)
        if (order.length>12) return null
      }
    }
  }
  let found = null
  for (const corners of order) {
    const {matched,fitted} = refine(image,corners)
    if (matched!==4) continue
    // Two orientations share the same marks. Check the reference
    // strips without assuming all 16 steps will be visible.
    try { measure(image,fitted) } catch { continue }
    if (found) {
      // Multiple scan lines can converge to the same physical mark.
      const epsilon=.01*Math.hypot(fitted[0][0]-fitted[1][0],fitted[0][1]-fitted[1][1])
      if (fitted.some(([x,y],i)=>Math.hypot(x-found[i][0],y-found[i][1])>epsilon)) return null
    } else found=fitted
  }
  return found
}

function median(list) {
  list.sort((a,b) => a-b)
  return list[Math.floor(list.length/2)]
}

export function measure(image, corners = anchors) {
  const {width, height, data} = image
  if (!width || !height || data.length !== width*height*4) throw Error('照片尺寸不正确。')
  const map = project(corners)
  function patch(cx,cy,ry,rx=6) {
    const samples = []
    for (let y = -ry; y <= ry; ++y) {
      for (let x = -rx; x <= rx; ++x) {
        const [px,py] = map(cx+x,cy+y)
        if (!(px >= 0 && px < width && py >= 0 && py < height)) throw Error(badPoints)
        const p = 4*(Math.floor(py)*width+Math.floor(px))
        if (data[p+3] < 250) throw Error('请使用没有透明区域的照片。')
        samples.push((54*data[p]+183*data[p+1]+19*data[p+2])/256)
      }
    }
    const y = median(samples)
    const mad = median(samples.map(s => Math.abs(s-y)))
    return {y, mad}
  }

  // One black and white reference for each column. This cancels much
  // of a horizontal lighting gradient. It cannot remove screen glare.
  const rows = [[], []]
  for (let i = 0; i < 16; i++) {
    const x = 37.5 + 27*i
    // The references span the entire chart. Use 23 of the 27 columns
    // to avoid overweighting one JPEG block. Keep each step itself
    // narrow to exclude light leaking from adjacent greys.
    const black = patch(x,280.5,2,11), white = patch(x,298.5,4,11)
    const range = white.y-black.y
    if (range < 25 || range < 5*Math.max(black.mad,white.mad)) throw Error(noRange)
    for (const row of [0,1]) {
      const {y,mad} = patch(x,row ? 350.5 : 228.5,20)
      const value = Math.max(0,Math.min(255,(y-black.y)*255/range))
      const noise = 255*Math.max(mad,black.mad,white.mad)/range
      rows[row][row ? 15-i : i] = {value, noise}
    }
  }
  if (rows.some(row => row[15].value-row[0].value < 90)) throw Error(noRange)

  const entries = []
  let rising = 0, falling = 0, spread = 0
  for (let i = 0; i < 16; ++i) {
    const first = rows[0][i].value, second = rows[1][i].value
    spread = Math.max(spread,Math.abs(first-second))
    let kind = 'start'
    if (i) {
      const steps = rows.map(row => {
        const diff = row[i].value-row[i-1].value
        const threshold = Math.max(2,2*row[i].noise,2*row[i-1].noise)
        return diff > threshold ? 1 : diff < -threshold ? -1 : 0
      })
      if (steps.every(s => s > 0)) { kind = 'up'; ++rising }
      else if (steps.some(s => s < 0)) { kind = 'down'; ++falling }
      else kind = 'flat'
    }
    entries.push({first, second, kind, noiseA:rows[0][i].noise, noiseB:rows[1][i].noise})
  }
  return {entries, rising, falling, spread}
}

export function csvText(entries, demo) {
  const text = ['input,step,target,forward,reverse,noise_forward,noise_reverse,change']
  entries.forEach(({first,second,noiseA,noiseB,kind},i) => {
    text.push([demo ? 'reference' : 'photo',i,i*17,first.toFixed(2),second.toFixed(2),
               noiseA.toFixed(2),noiseB.toFixed(2),kind].join(','))
  })
  return text.join('\r\n')+'\r\n'
}

function plot(svg, entries) {
  svg.replaceChildren()
  function add(tag,attrs,caption) {
    const node = document.createElementNS('http://www.w3.org/2000/svg',tag)
    for (const [name,value] of Object.entries(attrs)) node.setAttribute(name,String(value))
    if (caption !== undefined) node.textContent = caption
    svg.append(node)
  }
  const x = i => 36+19*i
  const y = level => 173-157*level/255
  const label = {fill:'#585b58','font-size':12}
  for (const shade of [0,85,170,255]) {
    const row = y(shade)
    add('path', {d:'M36 '+row+'H321',stroke:'#e1e2dc'})
    add('text', {...label,'text-anchor':'end',x:29,y:row+4},shade)
  }
  for (const step of [0,3,6,9,12,15])
    add('text', {...label,'text-anchor':'middle',x:x(step),y:192},step)
  add('path', {d:'M36 173L321 16',stroke:'#998957','stroke-width':2,'stroke-dasharray':'5 4'})
  for (const [key,stroke] of [['first','#1d2021'], ['second','#096996']]) {
    const points = entries.map((e,i) => [x(i),y(e[key])])
    add('polyline', {points:points.join(' '),fill:'none',stroke,'stroke-linejoin':'round',
                     'stroke-width':key === 'first' ? 2.5 : 1.6})
    for (const [cx,cy] of points) add('circle', {cx,cy,fill:stroke,r:key === 'first' ? 3.6 : 2})
  }
}

// Both frame modes put the same sentence on the future chart ramp.
// The 4.0.29+ optional underlay is flat on each side of x=240 here.
// Compare the earlier confirmation, not the underlay, against its
// actual glyphs. A column/row-only change has zero projection. No search
// for a best match: bright or dark JPEG speckles shouldn't pick an offset.
export function oldInk(image, previous, corners=anchors) {
  if(previous?.width!==480 || previous.height!==800 || previous.data.length!==480*800*4)
    throw Error('请使用对应版本的相框确认页。')
  const map=project(corners)
  const {width,height,data}=image
  const span=(i,j)=>Math.hypot(corners[i][0]-corners[j][0],corners[i][1]-corners[j][1])
  if(Math.min(span(0,1),span(2,3))<428 || Math.min(span(0,3),span(1,2))<744)
    throw Error('屏幕在照片里太小，无法比对笔画。请用保留四个圆心的原图。')
  if(!width||!height||data.length!==width*height*4)throw Error(badPoints)
  function yAt(x,y) {
    const p=4*(y*width+x)
    if(data[p+3]<250)throw Error('请使用没有透明区域的照片。')
    return (54*data[p]+183*data[p+1]+19*data[p+2])/256
  }
  // Pixel centres are half-integers. Use bilinear interpolation so that
  // a slight perspective error doesn't jump to the next whole stroke.
  function sample(x,y) {
    const [u,v]=map(x+.5,y+.5)
    const i=Math.floor(u-.5),j=Math.floor(v-.5),a=u-.5-i,b=v-.5-j
    if(!(i>=0&&j>=0&&i+1<width&&j+1<height))throw Error(badPoints)
    return (1-b)*((1-a)*yAt(i,j)+a*yAt(i+1,j))+b*((1-a)*yAt(i,j+1)+a*yAt(i+1,j+1))
  }
  const samples=(at,n,fn)=>Array.from({length:n},(_,i)=>fn(at+i))
  const range=median(samples(54,372,x=>sample(x,298)-sample(x,280)))
  if(range<35||sample(411,481)-sample(64,481)<.35*range)throw Error(noRange)
  const gain=255/range
  // Read one strip of the picture just once. y=442..467 covers the text,
  // y=469..494 is an independent, empty part of the same vertical ramp.
  const strip=samples(442,53,y=>samples(0,366,x=>sample(x+57,y)*gain))
  function half(start) {
    const w=152,h=26
    const m=new Float64Array(w*h),cols=new Float64Array(w),rows=new Float64Array(h)
    let n=0,energy=0
    for(let y=0;y<h;y++)for(let x=0;x<w;x++){
      if(previous.data[4*((y+442)*480+x+start)]<128){
        m[y*w+x]=1;cols[x]++;rows[y]++;n++
      }
    }
    for(let y=0;y<h;y++)for(let x=0;x<w;x++){
      const i=y*w+x
      m[i]-=cols[x]/h+rows[y]/w-n/(w*h)
      energy+=m[i]*m[i]
    }
    if(energy<240)throw Error('上一页的字形与此版本不符。')
    function fit(dx,dy) {
      let sum=0
      for(let y=0;y<h;y++){
        const row=strip[y+dy]
        for(let x=0;x<w;x++)sum+=m[y*w+x]*row[start-57+dx+x]
      }
      return -sum/energy
    }
    // Displaced templates and the blank band estimate local interference.
    // This is a conservative display hint, not a statistical test.
    const nulls=[-30,-19,-12,12,19,30].map(dx=>Math.abs(fit(dx,0)))
    const blank=Math.abs(fit(0,27))
    nulls.push(blank)
    const shift=fit(0,0)
    const floor=Math.max(2,1.5*blank,3*median(nulls))
    return {shift,floor}
  }
  const left=half(88),right=half(240)
  const direction=left.shift>left.floor&&right.shift>right.floor?1:
    left.shift<-left.floor&&right.shift<-right.floor?-1:0
  return {left,right,direction}
}

function bindMeter() {
  const byId = id => document.getElementById(id)
  const canvas = byId('input'), ctx = canvas.getContext('2d',{willReadFrequently:true})
  const prompts = ['左上','右上','右下','左下']
  const format = n => String(n).padStart(2,'0')
  const names = {start:'—', up:'变亮', down:'反向', flat:'接近'}
  const scores = byId('scores'), state = byId('state')
  let request = 0, original = null
  const points = []

  function clearResult() {
    scores.hidden = true
    byId('ghost').open=false
    byId('inspect').onclick=null
    byId('inkNumbers').textContent=byId('inkResult').textContent=''
    state.textContent = ''
    byId('csv').removeAttribute('href')
    byId('curve').replaceChildren()
    byId('values').replaceChildren()
  }
  function reset() {
    ++request
    clearResult()
    original = null
    points.length = 0
    canvas.width = canvas.height = 1
    byId('source').hidden = true
    byId('photo').value = ''
    byId('prompt').textContent = ''
  }
  function show(image, corners, demo) {
    try {
      const {entries,rising,falling,spread} = measure(image,corners)
      state.textContent = (demo || '本机照片')+'　两排同时变亮 '+rising+' / 15 段'
      const counts = '接近 '+(15-rising-falling)+' 段，至少一排反向 '+falling+' 段。'
      byId('comment').textContent = counts+'同一档两排最大差 '+spread.toFixed(1)+'。'+
        (demo ? '这是数字样张，不代表实屏。' :
          spread > 25 ? '两排差异较大，建议检查反光、阴影和定位点。' : '')
      if (!demo) {
        const width = (a,b) => Math.hypot(corners[a][0]-corners[b][0],corners[a][1]-corners[b][1])
        if (Math.min(width(0,1),width(2,3)) < 432)
          byId('comment').textContent += ' 屏幕在照片里偏小。保留四个圆点，让屏幕尽量占满画面后再比较。'
      }
      plot(byId('curve'),entries)
      entries.forEach(({first,second,kind},i) => {
        const row = byId('values').insertRow()
        for (const v of [format(i),first.toFixed(1),second.toFixed(1),names[kind]])
          row.insertCell().textContent = v
      })
      byId('csv').href = 'data:text/csv;charset=utf-8,'+encodeURIComponent(csvText(entries,demo))
      const inspect=byId('inspect')
      inspect.textContent=demo?'用数字样张自检':'核对旧笔画'
      inspect.onclick=()=>{
        const message=byId('inkResult'),numbers=byId('inkNumbers')
        message.textContent=numbers.textContent=''
        try {
          const mask=document.createElement('canvas'),ref=byId('previous')
          mask.width=480;mask.height=800
          if(ref.naturalWidth!==480||ref.naturalHeight!==800)throw Error('请等确认页加载完。')
          const c=mask.getContext('2d')
          c.drawImage(ref,0,0)
          const {left,right,direction}=oldInk(image,c.getImageData(0,0,480,800),corners)
          const describe=side=>side.shift.toFixed(1)+'（门槛 '+side.floor.toFixed(1)+'）'
          numbers.textContent='左半 '+describe(left)+'　右半 '+describe(right)
          message.textContent=demo?'数字样张自检，未测量屏幕。':
            direction===0?'左右未检出一致的旧字形，其他位置仍可能有残影。':
            '两侧都与旧字笔画吻合，原笔画处偏'+(direction>0?'暗。':'亮。')
        }catch(error){message.textContent=error.message}
      }
      scores.hidden = false
    } catch (error) {
      state.textContent = error.message
    }
  }
  function redraw(automatic = false) {
    clearResult()
    ctx.putImageData(original,0,0)
    const radius = Math.max(4,canvas.width/Math.max(1,canvas.clientWidth)*7)
    let adjusted = points
    if (points.length === 4) {
      try {
        if (automatic) {
          byId('prompt').textContent = '已自动定位，请核对四个圆心。'
        } else {
          const {matched,fitted} = refine(original,points)
          adjusted = fitted
          byId('prompt').textContent = matched === 4 ? '已对齐四个圆心，位置不准可撤回。' :
            '已识别 '+matched+' 个圆心，其余沿用点击位置。'
        }
        show(original,adjusted)
      } catch (error) {
        byId('prompt').textContent = '请撤回后重新选择。'
        state.textContent = error.message
      }
    } else byId('prompt').textContent =
      '第 '+(points.length+1)+' / 4 点　请点'+prompts[points.length]+'角的圆心'
    adjusted.forEach(([x,y]) => {
      ctx.beginPath()
      ctx.arc(x,y,radius,0,Math.PI*2)
      ctx.strokeStyle = '#222'
      ctx.lineWidth = radius*0.72
      ctx.stroke()
      ctx.strokeStyle = '#f8e747'
      ctx.lineWidth = radius*0.4
      ctx.stroke()
    })
    byId('undo').disabled = points.length === 0
    byId('manual').hidden = points.length !== 4
  }
  async function load(file, sample) {
    reset()
    const id = request
    state.textContent = '正在读取…'
    let bitmap
    try {
      if (file) {
        if (file.size > 20*1024*1024) throw Error('照片过大，请选择 20 MiB 以内的照片。')
        if (!['image/jpeg','image/png','image/webp'].includes(file.type))
          throw Error('请选择 JPEG、PNG 或 WebP 照片。')
        bitmap = await createImageBitmap(file)
      } else {
        bitmap = new Image()
        bitmap.src = byId('meter').sampleFrames[sample]
        await bitmap.decode()
      }
      if (id !== request) return
      if (bitmap.width*bitmap.height > 60000000) throw Error('请使用 6000 万像素以内的照片。')
      const factor = Math.min(1,3000/Math.max(bitmap.width,bitmap.height))
      canvas.width = Math.round(bitmap.width*factor)
      canvas.height = Math.round(bitmap.height*factor)
      ctx.drawImage(bitmap,0,0,canvas.width,canvas.height)
      const pixels = ctx.getImageData(0,0,canvas.width,canvas.height)
      if (!file) {
        show(pixels,anchors,sample ? '16 灰样图' : '四灰样图')
        canvas.width = canvas.height = 1
        return
      }
      byId('source').hidden = false
      original = pixels
      const corners = locate(pixels)
      if (corners) points.push(...corners)
      redraw(Boolean(corners))
    } catch (error) {
      if (id !== request) return
      reset()
      state.textContent = error.name === 'Error' ? error.message : '读取失败。请换用 JPEG 或 PNG 照片。'
    } finally {
      bitmap?.close?.()
    }
  }
  byId('photo').onchange = event => {
    const file = event.target.files[0]
    if (file) load(file)
  }
  canvas.onclick = event => {
    if (!original || points.length === 4) return
    const r = canvas.getBoundingClientRect()
    points.push([(event.clientX-r.left)*canvas.width/r.width,(event.clientY-r.top)*canvas.height/r.height])
    redraw()
  }
  byId('undo').onclick = () => {
    if (original && points.length) { points.pop(); redraw() }
  }
  byId('manual').onclick = () => {
    if (original) { points.length = 0; redraw() }
  }
  byId('clear').onclick = reset
  byId('demo4').onclick = () => load(null,0)
  byId('demo16').onclick = () => load(null,1)
  addEventListener('pagehide',reset)
}

if (typeof document !== 'undefined') bindMeter()
