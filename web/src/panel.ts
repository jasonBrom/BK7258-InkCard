import {Air} from './protocol'
import {band,reading,flash} from './data'
const raw=import.meta.glob<string>('../../docs/assets/screens/*.png',{query:'?url',import:'default',eager:true})
export function png(name:string){return raw['../../docs/assets/screens/'+name+'.png']}
export function screen(a:Air){
  if(a.page===1&&a.view===2&&a.photo<=1)return a.photo?'08album':'gallery_orbit'
  if(a.page===1&&a.photo===1)return 'gallery_relay'
  const special:Record<number,string>={1:'07history',7:'settings',10:'link',16:'hp_card',19:'directory',25:'alt_calibrated',35:'game_play',36:'bthome',37:'link'}
  return special[a.view]||['air_ready','02photo','03voice','book_absent','05nose','06link','game_empty','hub_functions'][a.page]||'boot_right'
}
// A projection, not a screen capture. Do not request private books,
// conversations or TF pictures just to fill a model.
export async function project(a:Air,src?:string){
  const frame=document.createElement('canvas')
  frame.width=480;frame.height=800
  const c=frame.getContext('2d')!
  const img=new Image()
  img.src=src||png(screen(a))
  await img.decode()
  c.drawImage(img,0,0,480,800)
  const paint=(x:number,y:number,w:number,h:number,value:string,size:number,inverse=false,center=false)=>{
    c.fillStyle=inverse?'black':'white'
    c.fillRect(x,y,w,h)
    c.fillStyle=inverse?'white':'black'
    c.font='600 '+size+'px "Microsoft YaHei", sans-serif'
    c.textBaseline='middle'
    c.textAlign=center?'center':'left'
    c.fillText(value,x+(center?w/2:2),y+h/2+1,w-4)
  }
  if(!src && screen(a)==='air_ready'){
    const quality=band(a.iaq)
    paint(288,22,95,40,flash(a),23,false,true)
    // Same power-source glyphs and pixel bounds as field_ui.inc.
    c.fillStyle='white';c.fillRect(389,28,57,26)
    c.fillStyle='black'
    const bar=(x:number,y:number,w:number,h:number)=>c.fillRect(x,y,w,h)
    if(a.charging){
      for(let j=0;j<12;j++){bar(417-j,30+j,10,1);bar(420-j,40+j,10,1)}
      bar(406,40,24,3)
    }else if(a.usb){
      bar(408,31,4,7);bar(420,31,4,7);bar(404,37,24,7);bar(409,44,14,3);bar(414,47,4,5)
    }else{
      bar(401,40,10,3);bar(423,40,11,3);bar(427,36,3,11)
    }
    paint(20,138,227,116,reading(a,'iaq'),106)
    paint(257,145,196,56,quality.i>=0?quality.label+'   '+quality.range:'待采样',26,true,true)
    paint(257,211,196,34,a.paused?'扫描前读数':quality.i<0?'':'校准 '+Math.min(a.accuracy,3)+'/3',22,false,true)
    c.fillStyle='white';c.fillRect(23,258,434,34)
    c.fillStyle='black'
    for(let k=0;k<7;k++)c.fillRect(28+61*k,272-(k===quality.i?10:0),56,k===quality.i?12:2)
    const fields=['temperature','humidity','pressure','tvoc','height','eco2'] as const
    fields.forEach((m,i)=>paint(i%2?260:26,348+119*Math.floor(i/2),190,50,reading(a,m),40))
    paint(19,651,439,55,a.paused?'传感器恢复中':'气阻   '+reading(a,'gas')+' kΩ',26)
  }
  if(a.page===3&&a.bookPages>0&&!src){
    c.fillStyle='white';c.fillRect(0,0,480,800)
    paint(20,30,440,85,'电子书',34)
    c.strokeRect(70,150,340,430)
    paint(70,296,340,74,'BOOK.TXT',40,false,true)
    paint(23,645,434,60,'当前页  '+(a.bookPage+1)+' / '+a.bookPages,28,false,true)
  }
  return frame
}
