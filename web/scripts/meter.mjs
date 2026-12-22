// Build a self-contained optical check. It also works offline over file://.
// No file picker or image handling is exposed to the device session.
import {readFileSync,writeFileSync} from 'node:fs'
import {fileURLToPath} from 'node:url'
const source=name=>readFileSync(new URL('../optics/'+name,import.meta.url),'utf8').replaceAll('\r\n','\n').trimEnd()
const masks=JSON.parse(source('masks.json'))
for (const [i,w] of [196,193].entries()){
  const frame=masks[i]
  if(frame.w!==w||frame.h!==60||frame.source.length!==7||
    !frame.source.every(s=>/^[A-Za-z0-9+/]+=*$/.test(s)&&Buffer.from(s,'base64').length===Math.ceil(w*60/8)))throw Error('invalid grade masks')
}
const analysis=source('measure.mjs').replace('export const Meter =','const Meter =')
const parts={LIBRARY:analysis,MASKS:JSON.stringify(masks),EVENTS:source('events.js')}
const html=source('layout.html').replace(/@@([A-Z]+)@@/g,(_,name)=>parts[name])+'\n'
if(html.includes('@@')||html.match(/https?:|file:|<script\s+src|fetch\s*\(|localStorage|sessionStorage/i)||
   !html.includes("default-src 'none'")||!html.includes("connect-src 'none'"))throw Error('meter must be offline')
writeFileSync(fileURLToPath(new URL('../public/meter.html',import.meta.url)),html)
