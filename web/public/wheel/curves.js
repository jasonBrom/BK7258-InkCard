'use strict';

// Firmware 4.1.4 host fixture. The rows in window.csv are embedded so a local
// copy also works over file://. Column numbers in the guide start at 1.
const rows = [
  [86400000,28800,1,2360,5100,101200,128400,1,1,786,3,2,174,0,2,12,60,2,0,0,0,0],
  [86700000,28900,1,2360,5100,101200,128400,1,1,780,3,2,174,0,2,12,60,2,0,0,0,0],
  [87000000,29000,1,2360,5100,101200,128400,1,1,788,3,2,174,0,2,12,60,2,0,0,0,0],
  [87300000,29100,1,2360,5100,101200,128400,1,1,796,3,2,174,0,2,12,60,2,0,0,0,0],
  [87600000,29200,1,2360,5100,101200,128400,1,1,804,3,2,174,0,2,12,60,2,0,0,0,0],
  [87900000,29300,1,2360,5100,101200,128400,1,1,772,3,2,174,0,2,12,60,2,0,0,0,0],
  [88200000,29400,1,2360,5100,101200,128400,1,1,780,3,2,174,0,2,12,60,2,0,0,0,0],
  [88500000,29500,1,2360,5100,101200,128400,1,1,788,3,2,174,0,2,12,60,2,0,0,0,0],
  [88800000,29600,1,2360,5100,101200,128400,1,1,796,3,2,174,0,2,12,60,2,0,0,0,0],
  [89100000,29700,1,2360,5100,101200,128400,1,1,804,3,2,174,0,2,12,60,2,0,0,0,0],
  [89400000,29800,1,2360,5100,101200,128400,1,1,772,3,2,174,0,2,12,60,2,0,0,0,0],
  [89700000,29900,1,2360,5100,101200,128400,1,1,780,3,2,174,0,2,12,60,2,0,0,0,0],
  [90000000,30000,1,2360,5100,101200,128400,1,1,788,3,2,174,0,2,12,60,2,0,0,0,0],
  [90300000,30100,1,2360,5100,101200,128400,1,1,832,3,2,183,0,2,12,60,2,0,0,0,0],
  [90600000,30200,1,2360,5100,101200,128400,1,1,876,3,2,192,0,2,12,60,2,0,0,0,0],
  [90900000,30300,1,2360,5100,101200,128400,1,1,880,3,2,201,0,2,12,60,2,0,0,0,0],
  [91200000,30400,1,2360,5100,101200,128400,1,1,924,3,2,210,0,2,12,60,2,0,0,0,0],
  [91500000,30500,1,2360,5100,101200,128400,1,1,968,3,2,219,0,2,12,60,2,0,0,0,0],
  [91800000,30600,1,2360,5100,101200,128400,1,1,1012,3,2,228,0,2,12,60,2,0,0,0,0],
  [92100000,30700,1,2360,5100,101200,128400,1,1,1056,3,2,237,0,2,12,60,2,0,0,0,0],
  [92400000,30800,1,2360,5100,101200,128400,1,1,1060,3,2,246,0,2,12,60,2,0,0,0,0],
  [92700000,30900,1,2360,5100,101200,128400,1,1,1104,3,2,255,0,2,12,60,2,0,0,0,0],
  [93000000,31000,1,2360,5100,101200,128400,1,1,1148,3,2,264,0,2,12,60,2,0,0,0,0],
  [93300000,31100,1,2360,5100,101200,128400,1,1,1192,3,2,273,0,2,12,60,2,0,0,0,0],
  [93600000,31200,1,2360,5100,101200,128400,1,1,1236,3,2,282,0,2,12,60,2,0,0,0,0],
  [93900000,31300,1,2360,5100,101200,128400,1,1,1240,3,2,291,0,2,12,60,2,0,0,0,0],
  [94200000,31400,1,2360,5100,101200,128400,1,1,1284,3,2,300,0,2,12,60,2,0,0,0,0],
  [94500000,31500,1,2360,5100,101200,128400,1,1,1328,3,2,309,0,2,12,60,2,0,0,0,0],
  [94800000,31600,1,2360,5100,101200,128400,1,1,1372,3,2,318,0,2,12,60,2,0,0,0,0],
  [95100000,31700,1,2360,5100,101200,128400,1,1,1380,3,2,318,0,2,12,60,2,0,0,0,0],
  [95400000,31800,1,2360,5100,101200,128400,1,1,1348,3,2,318,0,2,12,60,2,0,0,0,0],
  [95700000,31900,1,2360,5100,101200,128400,1,1,1356,3,2,318,0,2,12,60,2,0,0,0,0],
  [96000000,32000,1,2360,5100,101200,128400,1,1,1364,3,2,318,0,2,12,60,2,0,0,0,0],
  [96300000,32100,1,2360,5100,101200,128400,1,1,1372,3,2,318,0,2,12,60,2,0,0,0,0],
  [96600000,32200,1,2360,5100,101200,128400,1,1,1308,3,2,300,0,2,12,60,2,0,0,0,0],
  [96900000,32300,1,2360,5100,101200,128400,1,1,1240,3,2,291,0,2,12,60,2,0,0,0,0],
  [97200000,32400,1,2360,5100,101200,128400,1,1,1212,3,2,282,0,2,12,60,2,0,0,0,0],
  [97500000,32500,1,2360,5100,101200,128400,1,1,-1,3,2,-1,0,2,12,60,2,0,0,0,0],
  [97800000,32600,1,2360,5100,101200,128400,1,1,1156,3,2,264,0,2,12,60,2,0,0,0,0],
  [98100000,32700,1,2360,5100,101200,128400,1,1,1128,3,2,255,0,2,12,60,2,0,0,0,0],
  [98400000,32800,1,2360,5100,101200,128400,1,1,1060,3,2,246,0,2,12,60,2,0,0,0,0],
  [98700000,32900,1,2360,5100,101200,128400,1,1,1032,3,2,237,0,2,12,60,2,0,0,0,0],
  [99000000,33000,1,2360,5100,101200,128400,1,1,1004,3,2,228,0,2,12,60,2,0,0,0,0],
  [99300000,33100,1,2360,5100,101200,128400,1,1,976,3,2,219,0,2,12,60,2,0,0,0,0],
  [99600000,33200,1,2360,5100,101200,128400,1,1,948,3,2,210,0,2,12,60,2,0,0,0,0],
  [99900000,33300,1,2360,5100,101200,128400,1,1,880,3,2,201,0,2,12,60,2,0,0,0,0],
  [100200000,33400,1,2360,5100,101200,128400,1,1,852,3,2,192,0,2,12,60,2,0,0,0,0],
  [100500000,33500,1,2360,5100,101200,128400,1,1,824,3,2,183,0,2,12,60,2,0,0,0,0],
  [100800000,33600,1,2360,5100,101200,128400,1,1,786,3,2,174,0,2,12,60,2,0,0,0,0]
];
const iaq = rows.map(r => r[9] < 0 ? null : r[9] / 10);
const tvoc = rows.map(r => r[12] < 0 ? null : r[12]);
const elapsed = i => rows[i][0] - rows[0][0];
const at = id => document.getElementById(id);
const slider = at('slider');
const chart = at('chart');
const stopButtons = document.querySelectorAll('[data-at]');
const last = rows.length - 1;
const stops = {
  1: ['第一笔，卡片显示 79', '看文件的第 10 列。786 除以 10 是 78.6。首页只放整数，四舍五入就成了 79。'],
  30: ['两个多小时，升到了 138', '这时等效 TVOC 是 318 ppb。两张图共用一根时间轴，纵轴的刻度各看各的。'],
  38: ['两条线怎么一起断了？', '看第 4 列，温度还有 23.60 °C。第 10、13 列记的都是 −⁠1。这两项缺了读数，画图时就空出来。'],
  49: ['四小时后，又是 79', '这一笔和起点一样，IAQ 是 78.6，等效 TVOC 是 174 ppb。要是只看头尾，就漏掉了中间这段变化。']
};
const n2 = n => String(n).padStart(2, '0');
const stamp = ms => '+' + [Math.floor(ms / 3600000), Math.floor(ms / 60000) % 60, Math.floor(ms / 1000) % 60].map(n2).join(':');

let current = 29;
let x, y, left, width, height, cursor, thumb, drag;
function svg(tag, attrs, label = '', parent = chart) {
  const node = document.createElementNS('http://www.w3.org/2000/svg', tag);
  for (const [key, value] of Object.entries(attrs)) node.setAttribute(key, value);
  if (label) node.textContent = label;
  parent.append(node);
  return node;
}

function paint() {
  const printing = window.matchMedia('print').matches;
  width = printing ? 558 : slider.clientWidth;
  height = printing ? 460 : slider.clientHeight;
  if (!width || !height) return;
  left = width < 500 ? 33 : 42;
  const right = width - 19;
  const box = height * .31;
  const top = [height * .135, height * .615];
  x = i => left + elapsed(i) / elapsed(last) * (right - left);
  y = (j, value) => top[j] + box * (1 - (value - (j ? 140 : 60)) / (j ? 200 : 100));

  chart.replaceChildren();
  chart.setAttribute('viewBox', [0, 0, width, height].join(' '));
  for (const i of [0, 12, 24, 36, 48]) {
    for (const t of top) svg('line', { x1:x(i), x2:x(i), y1:t, y2:t+box, class:'minor' });
    svg('text', { x:x(i), y:height-2, 'text-anchor':'middle' }, n2(i/12) + ':00');
  }
  for (const [j, series] of [iaq, tvoc].entries()) {
    for (const v of (j ? [140, 240, 340] : [60, 110, 160])) {
      svg('line', { x1:left, x2:right, y1:y(j,v), y2:y(j,v), class:'grid' });
      svg('text', { x:left-9, y:y(j,v)+4, 'text-anchor':'end' }, String(v));
    }
    // Leave a gap in both series for a missing value. Never interpolate a reading.
    let path = '', move = true;
    series.forEach((v,i) => {
      if (v === null) { move = true; return; }
      path += (move ? 'M' : 'L') + x(i) + ' ' + y(j,v);
      if (series[i-1] === null || series[i+1] === null) {
        svg('circle', { cx:x(i), cy:y(j,v), r:3 });
      }
      move = false;
    });
    svg('path', { d:path, class:j ? 'line2' : 'line' });
  }
  cursor = svg('g', {});
  for (const t of top) {
    const y0 = t-3, y1 = t+box+3;
    svg('rect', { x:-7, y:y0, width:14, height:y1-y0, fill:'#ffe700', opacity:.7 }, '', cursor);
    svg('path', { d:'M0 '+y0+'V'+y1, stroke:'#14171b', 'stroke-width':1 }, '', cursor);
  }
  thumb = svg('g', {}, '', cursor);
  show(current);
}
function stepDescription(i) {
  if (stops[i+1]) return stops[i+1];
  let headline = '这一笔，首页显示 ' + Math.round(iaq[i]);
  let note = '第 10 列写的是 ' + rows[i][9] + '。除以 10 得到 IAQ。第 13 列的等效 TVOC 已经是 ppb，直接读就行。';
  if (i === 36 || i === 38) note = '这笔两项都有数。往' + (i===36 ? '后' : '前') + '移动一格，看看第 38 笔缺了什么。';
  if (i === 28) note = '这时等效 TVOC 已到了 318 ppb。往后移一格，看看 IAQ 有没有再升一点。';
  return [headline, note];
}
function show(i) {
  current = Math.max(0, Math.min(last, i));
  i = current;
  const rec = rows[i];
  const t = stamp(elapsed(i));
  const a = iaq[i] === null ? '无读数' : iaq[i].toFixed(1);
  const b = tvoc[i] === null ? '无读数' : tvoc[i] + ' ppb';
  const temp = rec[2] ? (rec[3] / 100).toFixed(2)+' °C' : '无读数';
  at('clock').textContent = t;
  at('position').textContent = n2(i+1) + ' / ' + rows.length;
  at('cap').textContent = '第 ' + (i+1) + ' 笔怎么读';
  at('iaq').textContent = iaq[i] === null ? '—' : a;
  at('tvoc').textContent = tvoc[i] === null ? '—' : String(tvoc[i]);
  [9, 12, 3].forEach((col, k) => {
    at('log'+k).textContent = String(rec[col]).replace('-', '−');
    at('v'+k).textContent = [a, b, temp][k];
  });
  const [title, note] = stepDescription(i);
  if (at('headline').textContent !== title) at('headline').textContent = title;
  if (at('explain').textContent !== note) at('explain').textContent = note;
  slider.setAttribute('aria-valuenow', String(i+1));
  slider.setAttribute('aria-valuetext', '第 '+(i+1)+' 笔，'+t+'，IAQ '+a+'，等效 TVOC '+b+'，温度 '+temp);
  at('back').disabled = i === 0;
  at('next').disabled = i === last;
  for (const btn of stopButtons) btn.setAttribute('aria-pressed', String(+btn.dataset.at === i+1));
  if (!cursor) return;
  cursor.setAttribute('transform', 'translate('+x(i)+',0)');
  thumb.replaceChildren();
  for (const [j,v] of [iaq[i],tvoc[i]].entries()) {
    if (v === null) continue;
    svg('circle', { cy:y(j,v), r:6.5, stroke:'#181a1d', 'stroke-width':3, fill:'#fff100' }, '', thumb);
  }
}

function pick(e) {
  const pos = e.clientX - slider.getBoundingClientRect().left;
  const near = Math.max(0, Math.min(last, Math.round((pos-left)/(x(last)-left)*last)));
  if (near !== current) show(near);
}
slider.addEventListener('pointerdown', e => {
  if (!e.isPrimary || e.button !== 0) return;
  slider.focus({preventScroll:true});
  slider.setPointerCapture(e.pointerId);
  drag = e.pointerId;
  pick(e);
});
slider.addEventListener('pointermove', e => {
  if (drag === e.pointerId) pick(e);
});
slider.addEventListener('lostpointercapture', () => { drag = undefined; });
slider.addEventListener('keydown', e => {
  const k = { ArrowLeft:-1, ArrowRight:1, ArrowUp:1, ArrowDown:-1,
    Home:-last, End:last, PageUp:12, PageDown:-12 };
  if (!Object.hasOwn(k, e.key) || e.ctrlKey || e.metaKey || e.altKey) return;
  e.preventDefault();
  show(current+k[e.key]);
});
at('back').onclick = () => show(current-1);
at('next').onclick = () => show(current+1);
for (const b of stopButtons) b.onclick = () => show(+b.dataset.at - 1);
function openRow() {
  if (/^#(?:[1-9]|[1-4][0-9])$/.test(location.hash)) show(Number(location.hash.slice(1))-1);
  else show(29);
}
openRow();
paint();
window.addEventListener('hashchange', openRow);
new ResizeObserver(paint).observe(slider);
window.addEventListener('beforeprint', paint);
window.addEventListener('afterprint', paint);
