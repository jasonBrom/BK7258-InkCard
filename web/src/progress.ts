// Report acknowledgments only. Finishing the byte stream is not a receipt
// for a TF commit, final CRC check or a reboot.
export type TransferInfo={percent:number,position:string,estimate:string,speed?:string}
export function remaining(seconds:number){
  const s=Math.max(1,Math.ceil(seconds))
  if(s<60)return s+' 秒'
  const minutes=Math.ceil(s/60)
  if(minutes<60)return minutes+' 分钟'
  const rest=minutes%60
  return Math.floor(minutes/60)+' 小时'+(rest?' '+rest+' 分':'')
}

export function trackTransfer(cycles=false){
  let total=0,first=0,started=0,latest=-1,sentAt=-Infinity
  return (done:number,size:number,now:number):TransferInfo|undefined=>{
    if(!Number.isSafeInteger(size)||size<=0||!Number.isSafeInteger(done)||done<0||done>size)return
    if(total!==size){
      total=size;first=done;started=now;latest=-1;sentAt=-Infinity
    }
    // Late native progress callbacks can repeat an older value. Keep the
    // displayed count monotonic and avoid rerendering the UI for every packet.
    if(done<=latest)return
    const initial=latest<=0
    latest=done
    if(!initial&&done<size&&now-sentAt<200)return
    sentAt=now
    const elapsed=(now-started)/1000
    // Include setup in the average, but avoid extrapolating an entire
    // book from one or two requests during connection warm-up.
    const bytes=done-first
    const stable=cycles||bytes>=Math.min(32768,Math.max(1024,size/128))
    const rate=elapsed>0?bytes/elapsed:0
    const estimate=done===size?'传输结束，等待确认':
      elapsed>=4&&stable&&rate>0?'传输约剩 '+remaining((size-done)/rate):!cycles&&elapsed>=4?'正在测速…':''
    const position=done.toLocaleString('zh-CN')+' / '+size.toLocaleString('zh-CN')+(cycles?' 轮':' B')
    const info:TransferInfo={position,percent:!cycles&&done*100<size?Math.floor(done*1000/size)/10:Math.floor(done*100/size),estimate}
    if(!cycles&&stable&&elapsed>=4&&done<size)info.speed=rate<1024?Math.round(rate)+' B/s':(rate/1024).toFixed(1)+' KiB/s'
    return info
  }
}
