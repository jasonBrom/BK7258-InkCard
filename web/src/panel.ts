import {Air} from './protocol'
import {band,reading,flash} from './data'
const raw=import.meta.glob<string>(['../../docs/assets/screens/*.png','!../../docs/assets/screens/tone_*.png'],{query:'?url',import:'default',eager:true})
export function png(name:string){return raw['../../docs/assets/screens/'+name+'.png']}
export function screen(a:Air,demo=false){
  if(a.view===0&&a.page===7&&a.focus===1)return 'hub_settings'
  if(a.view===0&&a.page===2){
    if(!demo&&!(a.flags&256))return '10offline'
    if(a.voice&1)return a.voice&8?'wake_key_silent':'wake_button'
    if(a.voice&8)return 'chat_silent'
  }
  if(a.page===3&&demo)return a.view===40?'lighthouse_list':a.view===3?'lighthouse_first':'lighthouse'
  if(a.page===1&&a.view===2&&a.photo<=1){
    const group=a.photo?['08album','frame_matte','frame_print','frame_reverse']:['gallery_orbit','orbit_matte','orbit_print','orbit_reverse']
    return group[a.canPrint?a.frameStyle:0]||group[0]
  }
  if(a.page===1&&a.photo===1)return 'gallery_relay'
  const special:Record<number,string>={
    1:'07history',7:'17settings',9:'tag_menu',10:'21status',16:'hp_card',
    19:[5,8,10,11,12,13,14,16].includes(a.focus)?'settings':'directory',
    20:'refresh_options',21:'guide',25:'alt_calibrated',26:'alt_menu',34:'voice_settings',35:'game_play',
    36:a.homeReady&&a.homeEnabled?'ha_wifi':'ha_wifi_setup',37:'link',39:'forget_clients',
    42:'pc_wait',46:a.focus===1?'energy_lan':a.focus===2?'energy_read':'energy',48:'purge_confirm',
  }
  return special[a.view]||['air_ready','02photo','03voice','book_absent','05nose','06link','game_empty','hub_functions'][a.page]||'boot_right'
}
// A projection, not a screen capture. Do not request private books,
// conversations or TF pictures just to fill a model.
export async function project(a:Air,src?:string,demo=false){
  const frame=document.createElement('canvas')
  frame.width=480;frame.height=800
  const c=frame.getContext('2d')!
  const img=new Image()
  img.src=src||png(screen(a,demo))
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
  if(!src && screen(a,demo)==='air_ready'){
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
    paint(253,140,204,69,'',20)
    c.fillStyle='black'
    bar(259,144,193,2);bar(259,144,5,60);bar(259,202,193,2)
    if(quality.i>=0){
      paint(265,148,74,52,quality.label,29,false,true)
      bar(343,160,2,28)
      paint(349,148,104,52,quality.range,21,false,true)
    }else paint(268,148,182,52,a.running?'采集中':'等待样本',26,false,true)
    paint(257,211,196,34,a.paused?'扫描前读数':quality.i<0?'':'校准 '+Math.min(a.accuracy,3)+'/3',22,false,true)
    c.fillStyle='white';c.fillRect(23,258,434,34)
    c.fillStyle='black'
    for(let k=0;k<7;k++){
      const x=28+61*k
      if(k===quality.i){
        bar(x,263,56,11)
        for(let j=0;j<7;j++)bar(x+21+j,278+j,14-2*j,1)
      }else{
        bar(x,272,56,2)
        if(k<quality.i)bar(x+25,265,6,3)
      }
    }
    const fields=['temperature','humidity','pressure','tvoc','height','eco2'] as const
    fields.forEach((m,i)=>paint(i%2?260:26,348+119*Math.floor(i/2),190,50,reading(a,m),40))
    paint(19,651,439,55,a.paused?'传感器恢复中':'气阻   '+reading(a,'gas')+' kΩ',26)
  }
  if(a.page===3&&a.bookCount>0&&!demo&&!src){
    // Status contains no personal title, cover art or text. Use only the
    // measured count and position to avoid requesting a book implicitly.
    c.fillStyle='white';c.fillRect(0,84,480,716)
    const count=Math.min(a.bookChoice,a.bookCount)
    paint(24,100,432,40,'TF    /    '+(a.view===40?'我的书架':'电子书'),26)
    c.strokeStyle='black';c.lineWidth=4;c.strokeRect(102,176,276,398)
    c.fillStyle='black';c.fillRect(115,178,4,394);c.fillRect(142,238,208,3)
    paint(140,315,210,80,String(count||'—').padStart(2,'0'),60,false,true)
    paint(24,630,432,64,a.bookPages>0?'第 '+a.bookPage+' / '+a.bookPages+' 页':'共 '+a.bookCount+' 本',29,false,true)
  }
  return frame
}
