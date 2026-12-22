import {Air} from './protocol'
export type Metric='iaq'|'temperature'|'humidity'|'pressure'|'gas'|'height'|'tvoc'|'eco2'
export const metrics:Record<Metric,[string,string,number]> = {
  iaq:['室内空气指数','IAQ',0],temperature:['温度','°C',1], humidity:['相对湿度','%',1],
  pressure:['大气压','hPa',1],height:['估算海拔','m',1], tvoc:['TVOC 等效','ppb',0],
  eco2:['eCO₂ 估算','ppm',0], gas:['气体电阻','kΩ',1],
}
export const metricKeys=Object.keys(metrics) as Metric[]
export const fmt=(value:number|null,n=0)=>value===null?'—':value.toFixed(n)
export const reading=(a:Air,m:Metric)=>fmt(a[m],metrics[m][2])
export const time=(n:number)=>new Date(n).toLocaleTimeString('zh-CN',{hour12:false,hour:'2-digit',minute:'2-digit',second:'2-digit'})
export function band(x:number|null){
  const levels=[50,100,150,200,250,350,500]
  const i=x===null||x<0?-1:levels.findIndex(y=>y>=Math.round(x))
  return {i,label:['优','良','中','较差','差','很差','极差'][i]||'等待采样',range:i<0?'—':(i?levels[i-1]+1:0)+'–'+levels[i]}
}
export function appendHistory(h:Air[],a:Air){
  const p=h.at(-1)
  if(!p||a.uptime<p.uptime||a.seq<p.seq)return [a]
  if(a.seq===p.seq)return h
  return h.concat(a).slice(-1200)
}
export const power=(a:Air)=>a.charging?'正在充电':a.usb?'USB 供电':'电池供电'
export const flash=(a:Air)=>a.mv>0?(a.mv/1000).toFixed(2)+' V':'—'
export function stale(a:Air):Air {
  return {...a,temperature:null,humidity:null,tvoc:null,eco2:null,iaq:null,gas:null,height:null,pressure:null,age:0xffffffff}
}
export const source='https://github.com/jasonBrom/BK7258-InkCard'
export function csv(history:Air[]){
  const title=['local_time_iso','sequence','age_ms','valid_flags','temperature_c','humidity_pct','pressure_hpa','iaq','tvoc_equiv_ppb','eco2_ppm','altitude_est_m','resistance_kohm','battery_mv']
  const lines=history.map(a=>[new Date(a.at).toISOString(),a.seq,a.age,a.flags,a.temperature,a.humidity,a.pressure,a.iaq,a.tvoc,a.eco2,a.height,a.gas,a.mv].join(','))
  return [title.join(','),...lines].join('\r\n')+'\r\n'
}
