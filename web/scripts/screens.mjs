// Encode only named, synthetic firmware test frames, never live screen data.
// Usage from web/ on Node 22.15+   node scripts/screens.mjs <INK_FRAMES>
import {crc32,deflateSync} from 'node:zlib'
import {readFileSync,writeFileSync} from 'node:fs'
import {join} from 'node:path'
import {fileURLToPath} from 'node:url'

const src=process.argv[2]
if(!src)throw Error('Specify the firmware INK_FRAMES directory.')
const dst=fileURLToPath(new URL('../../docs/assets/screens/',import.meta.url))
const names=('02photo 03voice 05nose 06link 07history 08album 20tag air_ready alt_calibrated '+
  'book_absent boot_left boot_right hub_settings settings link directory gallery_orbit '+
  'gallery_relay game_empty game_list game_play game_solved hp_card hp_collect hub_functions '+
  'ridge_challenge ridge_merge ridge_won ridge_library '+
  '17settings 21status guide tag_menu tag_connect refresh_options purge_confirm ha_wifi frame_options orbit_matte orbit_print orbit_reverse frame_matte frame_print frame_reverse').split(' ')
const words=(...values)=>{
  const b=Buffer.alloc(values.length*4)
  values.forEach((v,i)=>b.writeUInt32BE(v,i*4))
  return b
}
function block(type,bytes){
  const payload=Buffer.concat([Buffer.from(type),bytes])
  return Buffer.concat([words(bytes.length),payload,words(crc32(payload))])
}
function encode(name){
  const frame=readFileSync(join(src,name+'.raw'))
  if(frame.length!==48000)throw Error('Bad frame '+name)
  const rows=Buffer.alloc(61*800)
  for(let y=0;y<800;y++)frame.copy(rows,y*61+1,y*60,y*60+60)
  return Buffer.concat([
    Buffer.from('89504e470d0a1a0a','hex'),
    block('IHDR',Buffer.concat([words(480,800),Buffer.from([1,0,0,0,0])])),
    block('IDAT',deflateSync(rows,{level:9})),block('IEND',Buffer.alloc(0))
  ])
}
if(process.argv.includes('--folio'))names.push('lighthouse','lighthouse_list','lighthouse_first','lighthouse_next','lighthouse_end')
const frames=names.map(encode)
names.forEach((name,i)=>writeFileSync(join(dst,name+'.png'),frames[i]))
console.log('Encoded',names.length,'one-bit firmware fixtures.')
