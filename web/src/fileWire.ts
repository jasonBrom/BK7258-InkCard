import {check,DeviceError,FILE_WINDOW,Progress,str,u32} from './protocol'
type Pipe=Pick<import('./link').BleWire,'write'|'read'|'block'>
type Cipher=Awaited<ReturnType<typeof import('./link').negotiate>>

// The BLE transport is shared with OTA. File requests use their own message,
// receipt and nonce domains. Only a later D6 can make the file visible.
export async function bleFile(wire:Pipe,begin:()=>Promise<Cipher>,header:Uint8Array,data:Uint8Array,progress:Progress){
  const base=u32(header,4),size=u32(header,8)
  check(header.length===192&&header[0]===66&&header[1]===5&&data.length===u32(header,16)&&
    data.length>0&&data.length<=FILE_WINDOW&&base+data.length<=size,'无效传输范围')
  const cipher=await begin()
  const receipt=async(phase:number)=>{
    const iv=new Uint8Array(12);iv.set([70,phase])
    const reply=await cipher.decrypt(await wire.read(48,47000),iv)
    check(reply.length===32&&str(reply.subarray(0,4))==='ICF1'&&reply[4]===phase,'传输回执不符')
    if(reply[5])throw new DeviceError(reply[5])
    check(new DataView(reply.buffer,reply.byteOffset).getUint32(8)===base+(phase?data.length:0),'卡片确认位置不符')
  }
  await wire.write(await cipher.encrypt(header),false)
  await receipt(0)
  for(let i=0;i<data.length;i+=4096){
    const end=Math.min(data.length,i+4096)
    const iv=new Uint8Array(12);iv[0]=66;new DataView(iv.buffer).setUint32(8,base+i)
    const last=await wire.block(i/4096,await cipher.encrypt(data.subarray(i,end),iv))
    if(last){
      await receipt(1)
      check(end===data.length,'蓝牙传输提前结束')
      return
    }
    check(end<data.length,'未收到卡片分块回执')
    progress(base+end,size)
  }
}
