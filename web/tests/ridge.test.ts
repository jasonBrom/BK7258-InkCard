import {test} from 'node:test'
import assert from 'node:assert/strict'
import {readFileSync} from 'node:fs'
import {readGame} from '../src/game'
import {peakSlide,peakNew,peakDone,peakNext} from '../src/ridge.js'
import {crc32,put,parseSnapshot,Controller} from '../src/protocol'
import {Demo,simulated} from '../src/demo'
const moduleBytes=()=>new Uint8Array(readFileSync(new URL('../../examples/summit/G01.IGP',import.meta.url)))

test('IGP2 asset, standalone HTML and manager ship the same board and engine',()=>{
  const module=readGame(moduleBytes())
  assert.equal(module.engine,'ridge')
  assert.equal(module.title,'叠峰 1024')
  assert.deepEqual(module.rooms,[{par:0,tiles:peakNew(false,413).board},{par:3,tiles:peakNew(true,413).board}])
  const html=readFileSync(new URL('../public/1024.html',import.meta.url),'utf8').replaceAll('\r','')
  const code=readFileSync(new URL('../src/ridge.js',import.meta.url),'utf8').replaceAll('\r','')
  assert.equal(html.split('<script id="summit-engine">')[1].split('</script>')[0].trim(),code.split('export {')[0].trim())
  const old=simulated(10)
  assert.ok(parseSnapshot(old).canRidge)
  put(old,4,0x40103)
  assert.equal(parseSnapshot(old).canRidge,false)
})

test('Malformed IGP2 has no code or unbounded moves, even after CRC is recomputed',()=>{
  for(const i of [8,9,10,11,12,13,16,47,48,63,64,67,79,86,88,255]){
    const p=moduleBytes()
    p[i]=255;put(p,4,crc32(p.subarray(8)))
    assert.throws(()=>readGame(p))
  }
  for(const fill of [0,1]){
    const p=moduleBytes()
    p.fill(fill,48,64);put(p,4,crc32(p.subarray(8)))
    assert.throws(()=>readGame(p))
  }
  assert.throws(()=>readGame(moduleBytes().subarray(0,255)))
})

test('Three moves, stable undo, terminal states and no changes on a blocked direction',()=>{
  const start=peakNew(true,413)
  const first=peakSlide(start,3)!
  assert.deepEqual(first,peakSlide(start,3))
  assert.deepEqual([first.seed,first.score,first.spawn],[2022313431,256,3])
  const win=peakSlide(peakSlide(first,0)!,0)!
  assert.deepEqual([win.moves,win.end,win.score,win.spawn],[3,'win',1792,-1])
  assert.equal(peakSlide(win,3),null)
  const line=[1,2,1,2,2,1,2,1]
  assert.equal(peakDone([...line,...line]),'loss')
  assert.equal(peakSlide({...start,board:[...line,...line]},3),null)
  assert.equal(peakSlide(start,-1),null)
})

test('A full 456-move climb matches both the phone and firmware',()=>{
  const path=readFileSync(new URL('../../examples/summit/replay.txt',import.meta.url),'utf8').trim()
  let current=peakNew(false,1)
  for(const ch of path){
    const next=peakSlide(current,'URDL'.indexOf(ch))
    assert.ok(next)
    current=next
  }
  assert.deepEqual([current.end,current.score,current.moves,current.board[3]],['win',9192,456,10])
})

test('Random runs conserve tile mass, spawn from a moved lane and never double a result',()=>{
  const sum=(board:number[])=>board.reduce((acc,v)=>acc+(v?1<<v:0),0)
  const start=peakNew(false,5)
  const row=[1,1,1,1,1,1,2,0,2,2,3,3,0,0,0,0]
  const turn=peakSlide({...start,board:row},3)!
  assert.equal(turn.score,36)
  assert.deepEqual(turn.board.map((v,i)=>i===turn.spawn?0:v),[2,2,0,0,2,2,0,0,3,4,0,0,0,0,0,0])
  for(let seed=1;seed<128;seed++){
    let current=peakNew(false,seed)
    for(let i=0;i<250&&!current.end;i++){
      const dir=(i*17+(current.seed&7))%4
      const next=peakSlide(current,dir)
      if(!next)continue
      assert.equal(next.moves,current.moves+1)
      assert.equal(sum(next.board),sum(current.board)+(next.spawn<0?0:1<<peakNext(current.seed)))
      if(next.spawn>=0){
        const k=next.spawn
        assert.ok([k>=12,k%4===0,k<4,k%4===3][dir])
        assert.equal(next.board[k],peakNext(current.seed))
      }
      current=next
    }
  }
})

test('256-byte game module round-trips in preview storage without a real card',async()=>{
  const ctl=new Controller(new Demo()),p=moduleBytes()
  const cb=()=>{}
  await ctl.transfer(4,1,p,cb)
  assert.deepEqual(await ctl.transfer(4,1,null,cb),p)
})
