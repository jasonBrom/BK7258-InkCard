import {test} from 'node:test'
import assert from 'node:assert/strict'
import {Controller,DeviceError,encoder,fileName,originalType,packet,parseBooks,parseIndex,parseSnapshot,put,u32} from '../src/protocol'
import {validate} from '../src/media'
import {Demo,simulated} from '../src/demo'

test('TF originals have per-format slots, aliases and add-only transfers',async()=>{
  for(const [n,t] of Object.entries({'山 峰.epub':10,'KM.mObi':11,'A.AZW3':12,'s.azw':13,
    's.htm':14,'s.XHTML':14,'6.fb2':15,'文档.docx':16,'a.markdown':17,'录.txt':18,'A.PDB':19,'A.prc':11})){
    assert.equal(originalType(n),t)
  }
  for(const name of ['无后缀','epub','bad.zip','old.doc','other.kfx','m.pdf','t.apng'])assert.equal(originalType(name),undefined)
  assert.equal(fileName(12,7),'ICB07.AZW3')
  const mob=new Uint8Array(150);mob.set(encoder.encode('BOOKMOBI'),60)
  const epub=new Uint8Array(137);epub.set([80,75,3,4])
  assert.throws(()=>validate(10,mob))
  assert.throws(()=>validate(12,epub))
  assert.throws(()=>validate(19,mob.slice(0,93)))
  const card=new Controller(new Demo())
  const nothing=()=>{}
  const putBook=(i:number)=>card.transfer(10,i,epub,nothing)
  await putBook(2)
  await assert.rejects(putBook(2),DeviceError)
  await assert.rejects(card.transfer(10,2,epub,nothing,undefined,true))
  await assert.rejects(putBook(8))
  await card.transfer(12,7,mob,nothing)
  await card.transfer(18,0,encoder.encode('山间漫步'),nothing)
  await card.transfer(17,0,encoder.encode('# 过桥'),nothing)
  const index=await card.list()
  assert.equal(index.books,4)
  assert.deepEqual(index.slots[0],[2])
  assert.deepEqual(index.slots[2],[7])
  assert.equal(index.sizes.length,9)
  assert.deepEqual((await card.shelf(index,0)).map(b=>b.type),[10,12,18])
  assert.equal((await card.shelf(index,3))[0].title,'ICB00.MD')
  assert.deepEqual(await card.transfer(12,7,null,nothing),mob)
  await card.transfer(12,7,'remove',nothing)
  await assert.rejects(card.shelf(index,0),DeviceError)
  assert.equal((await card.list()).books,3)
})

test('display titles from the card never become remote file paths or stale indices',async()=>{
  const inv=packet(0,3,1);inv[68]=inv[81]=inv[79]=1;put(inv,8,22);put(inv,84,102)
  const index=parseIndex(inv)
  const data=packet(0,12,1);data[4]=data[6]=1;put(data,8,index.revision)
  const title=encoder.encode('远方的河')
  data.set([11,255,title.length,1],12);put(data,16,5358003);data.set(title,20)
  const [book]=parseBooks(data,index,0)
  assert.deepEqual(book,{index:0,type:11,slot:255,title:'远方的河',clipped:true,size:5358003})
  data[14]=53;assert.throws(()=>parseBooks(data,index,0));data[14]=title.length
  data[20]=255;assert.throws(()=>parseBooks(data,index,0))
  put(data,8,103);assert.throws(()=>parseBooks(data,index,0))
  let calls=0
  const card=new Controller({name:'test',async exchange(q){
    calls++
    assert.deepEqual([...q.slice(0,4)],[68,1,20,0])
    assert.equal(u32(q,4),22);assert.equal(u32(q,8),102)
    return packet(0,1,1)
  },async close(){}})
  await card.openBook(index,0)
  await assert.rejects(card.openBook(index,1))
  await assert.rejects(card.openBook(parseIndex(new Uint8Array(192)),0))
  await assert.rejects(card.transfer(11,255,null,()=>{}))
  assert.equal(calls,1)
  const a=simulated(2)
  put(a,112,1);put(a,116,34);a[182]=3;a[183]=2;put(a,184,3);put(a,188,0xee443322)
  const s=parseSnapshot(a)
  assert.deepEqual([s.bookPage,s.bookPages,s.bookCount,s.bookChoice,s.chapters,s.bookCRC],[1,34,3,2,3,0xee443322])
})
