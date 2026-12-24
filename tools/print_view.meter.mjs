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
    // Average the best plateau instead of choosing its top left pixel.
    let count = 0, sumX = 0, sumY = 0
    for (let y = -6; y <= 6; ++y) {
      for (let x = -6; x <= 6; ++x) {
        const fx = px+(a*x+b*y)/4, fy = py+(c*x+d*y)/4
        const score = probe(fx,fy)
        if (score > best) { best = score; count = 0; sumX = sumY = 0 }
        if (score === best) { ++count; sumX += fx; sumY += fy }
      }
    }
    ++matched
    return count ? [sumX/count,sumY/count] : point
  })
  return {matched, fitted}
}

function median(list) {
  list.sort((a,b) => a-b)
  return list[Math.floor(list.length/2)]
}

export function measure(image, corners = anchors) {
  const {width, height, data} = image
  if (!width || !height || data.length !== width*height*4) throw Error('照片尺寸不正确。')
  const map = project(corners)
  function patch(cx,cy,ry) {
    const samples = []
    for (let y = -ry; y <= ry; ++y) {
      for (let x = -6; x <= 6; ++x) {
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
    const black = patch(x,280.5,2), white = patch(x,298.5,4)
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
      scores.hidden = false
    } catch (error) {
      state.textContent = error.message
    }
  }
  function redraw() {
    clearResult()
    ctx.putImageData(original,0,0)
    const radius = Math.max(4,canvas.width/Math.max(1,canvas.clientWidth)*7)
    let adjusted = points
    if (points.length === 4) {
      try {
        const {matched,fitted} = refine(original,points)
        adjusted = fitted
        byId('prompt').textContent = matched === 4 ? '已对齐四个圆心，位置不准可撤回。' :
          '已识别 '+matched+' 个圆心，其余沿用点击位置。'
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
      redraw()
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
  byId('clear').onclick = reset
  byId('demo4').onclick = () => load(null,0)
  byId('demo16').onclick = () => load(null,1)
  addEventListener('pagehide',reset)
}

if (typeof document !== 'undefined') bindMeter()
