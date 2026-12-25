// Isolated preview. No serial, network, persistence or access to user history.
import {panelRequest,check,crc32,delay,encoder,Link,packet,put,u32} from './protocol'
import {Type,isOriginal,fileName} from './protocol'
import {validate} from './media'
export function sample(i:number){
  const t=i/27
  return {iaq:Math.round(62+6*Math.sin(t)+3*Math.cos(t*2)+.6*Math.sin(i/3)),
    temp:23.6+.9*Math.sin(t*.36)+.08*Math.sin(i/6),
    rh:51.8-1.5*Math.cos(t)+.3*Math.sin(i/7),
    gas:126+8*Math.sin(t*.8)+3*Math.sin(i/6),pressure:1012.3+.3*Math.sin(t*.3)}
}
export function simulated(i:number) {
  const r=packet(0);r[3]=1
  const d=sample(i)
  const values=[0x40104,i+1,1220,319|16384|(1<<17),1,3945,Math.round(d.temp*100),Math.round(d.rh*100),Math.round(d.pressure*100),Math.round(d.gas*1000),d.iaq*10,143,716,10,3600000+i*3000]
  values.forEach((x,k)=>put(r,4+k*4,x))
  r[67]=3;r[69]=0;r[71]=1;put(r,72,101325);r[77]=2;r[78]=1;r[135]=3;put(r,140,Math.round((1013.25-d.pressure)*83))
  return r
}
export class Demo implements Link {
  name='样机预览'
  private i=155
  private page=0
  private view=0
  private picture=0
  private style=0
  private method=1
  private prefs=new Uint8Array(7)
  private gray=0
  private files=new Map<number,Uint8Array>()
  private temp?:{k:number,b:Uint8Array,pos:number,crc:number,read:boolean}
  private revision=1
  private books(){return [...this.files.keys()].filter(k=>k>>8===2||isOriginal(k>>8))}
  private photoIDs(){return [...this.files.keys()].filter(k=>k>>8===1).map(k=>k&255).sort((a,b)=>a-b)}
  async close(){this.files.clear()}
  async exchange(q:Uint8Array){
    await delay(4)
    const op=q[1],type=q[2],slot=q[3],k=type*256+slot
    const r=packet(0,op,1)
    if(q[0]===74){
      if(op>0)throw new Error('此项需要实机，预览不会启动采集')
      r[0]=74;r[3]=0;r[15]=r[26]=r[27]=1;r.set(encoder.encode('INKJOB01'),176);r[184]=17
      return r
    }
    if(op===20){r[4]=1;r.set(this.prefs,5);return r}
    if(op===2&&type===5){
      const expected=panelRequest(slot,q[4],this.prefs[slot])
      check(expected.every((value,i)=>q[i]===value),'预览设置已变化，请重新读取')
      this.prefs[slot]=q[4]
      this.style=this.prefs[5]
      const mode=this.prefs[6]||[2,5,6,7][this.prefs[2]]
      this.method=mode<=5?mode-1:1
      this.gray=mode>=6?mode-5:0
      return r
    }
    if(op===0){
      const a=simulated(this.i++);a[64]=this.page;a[65]=this.view;a[76]=this.picture;a[133]=this.style;a[134]=this.method
      const on=this.page===1&&this.view===2&&!!this.gray&&(this.picture>=2||this.gray===2)
      a[135]|=(this.gray<<2)|(on?128:0)|(Math.max(0,this.prefs[2]-1)<<4)
      a[182]=this.books().length
      a[77]=2+[...this.files.keys()].filter(k=>k>>8===1).length
      return a
    }
    if(op===12){
      if(u32(q,8)!==this.revision){r[1]=7;return r}
      const rows=this.books()
      r[4]=rows.length;r[5]=type;put(r,8,this.revision)
      for(const key of rows.slice(type,type+3)){
        const p=12+60*r[6]++,t=(key>>8) as Type,i=key&255
        const name=encoder.encode(fileName(t,i))
        r.set([t,i,name.length],p);put(r,p+4,this.files.get(key)!.length);r.set(name,p+8)
      }
      return r
    }
    if(op===1){
      if(type===23){
        const method=slot&3,layout=!!(slot&16),style=(slot>>2)&3
        if(slot>=32||method===3||(layout?!method:!!style))r[1]=3
        else if(this.page!==1||![0,2,41].includes(this.view))r[1]=2
        else{if(layout)this.style=style;this.gray=method;this.view=2}
        return r
      }
      if(type===21){
        if(this.page!==1||![0,2,41].includes(this.view))r[1]=2
        else if(slot>=64||(slot&15)>4)r[1]=3
        else{this.style=slot>>4;this.method=slot&15;this.gray=0;this.view=2}
        return r
      }
      if(type===19||type===20)throw new Error('请连接卡片后阅读原书')
      if([0,1,2,3,4,5,6,7,10,11,15,16].includes(type)){
        this.page=type===16||type===10?0:type===11?1:type===15?3:type;this.view=type===16?25:type===10?1:type===5?10:0
        if(type===11){
          const index=this.photoIDs().indexOf(slot)
          if(index<0){r[1]=4;return r}
          this.view=2;this.picture=index+2
        }
        if(type===15)this.view=this.books().length>1?40:3
      }else if(type===12||type===13){
        if(this.page===1){
          this.view=2
          const count=2+this.photoIDs().length
          this.picture=(this.picture+(type===12?-1:1)+count)%count
        }else if(this.view!==1&&this.view!==3)r[1]=2
      }
      else if(type===17)throw new Error('气体扫描需要实机')
      return r
    }
    if(op===2||op===11)throw new Error('预览不会修改卡片设置')
    if(op===3){
      r[68]=1;r[79]=this.books().length;r[81]=1;put(r,84,this.revision)
      for(const [key,v] of this.files){
        const t=key>>8,n=key&255
        if(t===1||t===4){r[(t===1?16:30)+(n>>3)]|=1<<(n%8);r[t===1?4:5]++}
        else if(isOriginal(t))r[69+t-10]|=1<<n
        else put(r,32+t*4,v.length)
      }
      return r
    }
    if(op===10){this.temp=undefined;return r}
    if(op===4||op===7){
      if(op===4&&this.files.has(k)&&!q[4]){r[1]=15;return r}
      const b=op===4?new Uint8Array(u32(q,8)):this.files.get(k)
      if(!b){r[1]=4;return r}
      this.temp={k,b,pos:0,read:op===7,crc:op===7?crc32(b):u32(q,12)}
    }
    const x=this.temp
    check(x&&x.k===k,'预览传输未初始化')
    put(r,8,x.b.length);put(r,12,x.crc)
    const pos=u32(q,4)
    if(op===5){
      check(x.pos===pos&&!x.read,'偏移错误')
      x.b.set(q.subarray(16,16+Math.min(x.b.length-pos,176)),pos)
      x.pos=Math.min(x.b.length,pos+176);put(r,4,x.pos)
    }else if(op===8){r.set(x.b.subarray(pos,pos+176),16);put(r,4,pos)}
    else if(op===6){
      check(crc32(x.b)===x.crc,'校验失败')
      this.revision++;this.files.set(k,validate(type as Type,x.b));this.temp=undefined
    }else if(op===9){this.revision++;this.files.delete(k);this.temp=undefined;if(type===1)this.picture=0}
    return r
  }
}
