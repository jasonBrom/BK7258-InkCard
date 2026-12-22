import {check,concat,Controller,crc32,encoder,jobPacket,Progress,str,u16,u32} from './protocol'

export function records(raw:Uint8Array,id:number,tag:number,profile:number,crc:number) {
  check(raw.length===200&&crc32(raw)===crc,'采集数据校验失败')
  const ticks = profile===1?[5,2,10,30,5,5,5,5,5,5]:[24,2,22,2,22,24,24,24,24,24]
  const rows:number[][]=[]
  for(let j=0;j<10;j++){
    const p=raw.subarray(j*20,j*20+20)
    const seq=u16(p,0),ms=u32(p,2),temp=(u16(p,6)<<16)>>16,rh=u16(p,8),pa=u32(p,10)&0xffffff,r=u32(p,13)
    check(seq>0&&seq===u16(raw,0)&&p[17]===j&&p[19]===tag,'步骤、标签或周期号不一致')
    check(temp>=-4000&&temp<=8500&&rh<=10000&&pa>=30000&&pa<=110000&&r>0&&r<=110000000,'读数超出存储范围')
    if(j>0){
      const prev=rows[j-1],expected=ticks[j]*140
      check(((p[18]-prev[5])&255)===ticks[j]&&Math.abs(((ms-prev[6])>>>0)-expected)<=115+expected/8,'加热步骤丢失或时间不连续')
    }
    // The offline writer uses anonymous board / sensor IDs 1, 1.
    rows.push([1,1,id,seq,j,p[18],ms,temp,rh,pa,r,tag,crc])
  }
  return rows
}
export async function fetchBatch(device:Controller,id:number,segment:number,progress:Progress,signal:AbortSignal){
  check(Number.isInteger(segment)&&segment>=1&&segment<=96&&Number.isInteger(id)&&id>0&&id<0x10000000,'任务号或批次号无效')
  async function ask(seg=0,row=0,part=0) {
    signal.throwIfAborted()
    const q=jobPacket(3,id)
    q.set([seg,row,part],12)
    const a=await device.send(q)
    check(u32(a,4)===id && a[32]===seg && a[33]===row && a[34]===part,'采集任务应答错位')
    return a
  }
  const header=await ask(),p=header.subarray(40,60)
  check(str(p.subarray(0,4))==='J017'&&u32(p,4)===id&&u32(p,8)>0&&crc32(p.subarray(0,16))===u32(p,16),'任务清单校验失败')
  const [hp,goal,repeat,tag]=p.subarray(12,16)
  check(hp>=1&&hp<=3&&repeat<=48&&repeat>=1&&(goal===200||goal>=1&&goal<=60)&&segment<=repeat*(hp===3?2:1)&&tag<=2,'批次号超出任务范围')
  const profile=hp===3?(segment%2?1:2):hp
  const meta=await ask(segment),count=meta[35]
  check(count>0&&count<=goal&&meta[36]===profile&&meta[37]===tag,'批次数据或加热参数不匹配')
  const lines:string[]=[]
  progress(0,count)
  let last:number[]|undefined
  for(let i=1;i<=count;i++){
    const a=await ask(segment,i),b=await ask(segment,i,1)
    check(a[35]===count&&b[35]===count&&u32(a,36)===u32(b,36),'读取中批次发生变化，请稍后再试')
    const raw=concat(a.subarray(40,140),b.subarray(40,140))
    const rows=records(raw,id,tag,profile,u32(a,36))
    if(last){
      const first=rows[0], missed=first[3]-last[3]-1
      check(missed>=0,'采集周期号重复或倒退')
      const ticks=profile===1?5:24, skipped=missed*(profile===1?77:192)
      const ms=(first[6]-last[6])>>>0
      check(((first[5]-last[5])&255)===((skipped+ticks)&255)&&ms>0&&
        Math.abs(ms-(skipped+ticks)*140)<=115+Math.floor(ticks*140/8)+Math.floor(skipped*4.2),'相邻周期之间的时间或加热序列不一致')
    }
    last=rows[9]
    for(const row of rows)lines.push(row.join(',')+'\n')
    progress(i,count)
  }
  return {bytes:encoder.encode(lines.join('')),profile,count,partial:!!meta[38]||goal!==200&&count<goal}
}
