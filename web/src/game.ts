import {u32,check,crc32} from './protocol'
const signed=(b:number)=>b<<24>>24
export function readGame(b:Uint8Array){
  check(b.length===256&&u32(b,0)===0x31504749&&crc32(b.subarray(8))===u32(b,4),'IGP1 模块格式或校验值错误')
  const [w,h,count,n,bytes]=b.subarray(8,13)
  check(w>=2&&w<=5&&h>=2&&h<=5&&count>0&&count<=8&&n>0&&n<=16&&bytes>0&&bytes<=30&&!(b[13]|b[14]|b[15]),'模块不符合卡片规格')
  const title=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(b.subarray(16,16+bytes))
  check(title.trim()===title&&/^[ -~\u4e00-\u9fff]+$/.test(title),'游戏标题只能使用中文、数字或可打印的英文字符')
  const levels=Array.from({length:count},(_,i)=>{
    const p=48+i*12,initial=u32(b,p),goal=u32(b,p+4),cursor=b[p+8]
    check(initial<2**(w*h)&&goal<2**(w*h)&&initial!==goal&&cursor<w*h&&!(b[p+9]|b[p+10]|b[p+11]),'无效的初始棋面或目标')
    return {initial,goal,cursor}
  })
  const ops=Array.from({length:n},(_,i)=>{
    const at=144+i*4,op=b[at],dx=signed(b[at+1]),dy=signed(b[at+2]),skip=b[at+3]
    check(op>=1&&op<=6&&Math.abs(dx)<=4&&Math.abs(dy)<=4&&((op===4||op===5)?skip>0&&skip<n-i:skip===0),'无效的游戏指令')
    return {op,dx,dy,skip}
  })
  return {w,h,title,levels,ops}
}
export type Game=ReturnType<typeof readGame>
export function apply(g:Game,cells:number,cursor:number){
  const {ops,w,h}=g
  for(let i=0;i<ops.length;i++){
    const {op,dx,dy,skip}=ops[i]
    const col=cursor%w+dx,row=Math.floor(cursor/w)+dy
    const bit=col>=0&&row>=0&&col<w&&row<h?1<<(row*w+col):0
    const lit=!!(cells&bit),here=1<<cursor
    switch(op){
      case 1:cells^=bit;break
      case 2:cells|=bit;break
      case 3:cells&=~bit;break
      case 4:if(!lit)i+=skip;break
      case 5:if(lit)i+=skip;break
      case 6:if(bit&&lit!==!!(cells&here))cells^=bit|here
    }
  }
  return cells
}
