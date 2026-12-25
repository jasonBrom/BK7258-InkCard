import {test} from 'node:test'
import assert from 'node:assert/strict'
import {loadHost,rememberHost} from '../src/hosts'
const directIP='192.168.58.1'
import type {HostInfo} from '../src/desktop'

function memory(){
  const values=new Map<string,string>()
  return {getItem:(k:string)=>values.get(k)??null,setItem:(k:string,v:string)=>{values.set(k,v)}}
}
const wifi:HostInfo={method:'wifi',slot:4,target:'192.168.7.12'}
const ap={ip:directIP,direct:true}

test('A hotspot and a subsequent wired connection keep the last LAN address',()=>{
  const store=memory()
  assert.deepEqual(loadHost(store),{last:null,lan:''})
  rememberHost(wifi,{ip:'10.0.1.12',direct:false},store)
  assert.equal(loadHost(store).lan,wifi.target)
  rememberHost({...wifi,target:directIP},ap,store)
  assert.deepEqual(loadHost(store),{last:{method:'wifi',slot:4},lan:wifi.target})
  for(const method of ['serial','bluetooth'] as const){
    rememberHost({method,slot:2,target:'COM9'},ap,store)
    assert.deepEqual(loadHost(store),{last:{method,slot:2},lan:wifi.target})
    rememberHost({method,slot:2,target:'COM9'},{ip:'',direct:false},store)
    assert.equal(loadHost(store).lan,wifi.target)
  }
  rememberHost({method:'serial',slot:1,target:'COM9'},{ip:'172.31.90.2',direct:false},store)
  assert.equal(loadHost(store).lan,'172.31.90.2')
})

test('Upgrade an old LAN preference, ignore a previous AP, never save a public target',()=>{
  const store=memory()
  store.setItem('ink.last',JSON.stringify(wifi))
  rememberHost({...wifi,target:directIP},ap,store)
  assert.equal(loadHost(store).lan,wifi.target)
  for(const target of [directIP,'','127.0.0.1','169.254.9.2','10.0.0.256','10.0.1.01','172.32.0.1','172.15.0.8','192.167.1.15','8.8.8.8','localhost','http://10.0.0.1']){
    const empty=memory()
    empty.setItem('ink.last',JSON.stringify({...wifi,target}))
    assert.equal(loadHost(empty).lan,'')
    rememberHost({...wifi,target},{ip:target,direct:false},empty)
    assert.equal(loadHost(empty).lan,'')
  }
  for(const target of ['10.1.2.3','172.16.0.4','192.168.1.4']){
    const s=memory()
    rememberHost({...wifi,target},{ip:target,direct:true},s)
    assert.equal(loadHost(s).lan,'')
    rememberHost({...wifi,target},{ip:target,direct:false},s)
    assert.equal(loadHost(s).lan,target)
  }
})

test('Malformed preferences and disabled storage do not break a connected session',()=>{
  const store=memory()
  store.setItem('ink.lan',wifi.target)
  for(const broken of ['{','false','null','{"method":"wifi","slot":-1}','{"method":"other","slot":2}']){
    store.setItem('ink.last',broken)
    assert.deepEqual(loadHost(store),{last:null,lan:wifi.target})
  }
  const deny=()=>{throw new Error('storage disabled')}
  for(const blocked of [{getItem:deny,setItem:deny},{...store,setItem:deny}]){
    assert.doesNotThrow(()=>rememberHost(wifi,{ip:wifi.target,direct:false},blocked))
    assert.doesNotThrow(()=>loadHost(blocked))
  }
})
