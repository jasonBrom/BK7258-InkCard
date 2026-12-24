import {test} from 'node:test'
import {readFileSync} from 'node:fs'
import {runInNewContext} from 'node:vm'
import assert from 'node:assert/strict'

const ambient=readFileSync(new URL('../../desktop/lab/ambient.js',import.meta.url),'utf8')
const now=1720000000000
function draw(points:unknown[]){
  const handlers:Record<string,(e:unknown)=>void>={}
  const cursor:Record<string,string>={}
  const plot=runInNewContext(ambient+'\nairDesk.points=input;amTrend()',{
    input:points,icon:()=>'',state:{page:5},
    Date:class extends Date{static now(){return now}},
    document:{addEventListener:(key:string,h:typeof handlers[string])=>{handlers[key]=h}},
    $:()=>({setAttribute:(a:string,b:string)=>{cursor[a]=b}}),
    DOMPoint:class{matrixTransform(){return {x:466}}}
  }) as string
  const hover=(begin:number,end:number)=>{
    const svg={dataset:{begin,end},getScreenCTM:()=>({inverse:()=>null})}
    handlers.pointermove({target:{closest:()=>svg}})
    return cursor
  }
  assert.doesNotMatch(plot,/NaN|Infinity/)
  return {plot,hover}
}
const point=(seq:number,iaq:number|null,panel?:number)=>({stamp:now-30000+seq*3000,ms:seq*3000,seq,iaq,panel})

test('Windows lab fits visible samples and centres the singleton cursor',()=>{
  assert.match(draw([point(1,null)]).plot,/等待室内气体指数数据/)
  const only=point(2,52)
  const {plot,hover}=draw([point(-400,32),point(1,null),only,point(3,null)])
  assert.match(plot,/cx="466.00"/)
  assert.equal(plot.match(/<circle /g)?.length,1)
  const cursor=hover(only.stamp,only.stamp)
  assert.equal(cursor.visibility,'visible')
  assert.equal(cursor.d,'M466 20V195')
})

test('Windows lab shows the real time span including a panel trace and a lost packet',()=>{
  const {plot}=draw([point(1,null),point(2,10,8),point(3,12,9),point(5,13,10),point(6,null)])
  assert.match(plot,/d="M70\.00 [\d.]+L334\.00 [\d.]+M862\.00 [\d.]+"/)
  assert.equal(plot.match(/<circle /g)?.length,6)
  assert.equal(plot.match(/y="220"/g)?.length,3)
  assert.match(plot,/3 个有效点/)
})
