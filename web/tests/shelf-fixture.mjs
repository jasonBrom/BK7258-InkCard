// In-browser test double for the MyGo bridge in console.mjs.
// No Web Serial / Bluetooth API, file writes, real bridge or card is used.
export async function shelfFixture(png) {
  const image=new Image()
  image.src='data:image/png;base64,'+png
  await image.decode()
  const canvas=document.createElement('canvas')
  const width=canvas.width=image.naturalWidth,height=canvas.height=image.naturalHeight
  const ctx=canvas.getContext('2d')
  ctx.drawImage(image,0,0)
  const rgba=ctx.getImageData(0,0,width,height).data
  const cover=new Uint8Array(Math.ceil(width/8)*height)
  for(let i=0;i<width*height;i++)if(rgba[i*4]>127)cover[i>>3]|=128>>(i%8)
  const enc=text=>new TextEncoder().encode(text)
  const files=[
    [10,0,'雾线以北','山岚手记',4966,width,height,cover],
    [2,0,'窗前的风','',158,0,0,new Uint8Array()],
    [12,255,'山海之间与夜行列车上的十二个故事','旅行札记',895852,344,110,new Uint8Array(43*110).fill(0x66)]
  ]
  function word(bytes,offset,value){new DataView(bytes.buffer).setUint32(offset,value,true)}
  function crc32(bytes){
    let n=-1
    for(const b of bytes){
      n^=b
      for(let k=0;k<8;k++)n=(n>>>1)^((n&1)?0xedb88320:0)
    }
    return (n^-1)>>>0
  }
  // Same scan-line deltas as ICJ2. Use the older ICJ1 envelope for
  // unillustrated books or data that does not fit a shorter packet.
  function packed(bits,stride){
    const delta=bits.map((x,i)=>x^(i>=stride?bits[i-stride]:0))
    const body=[]
    let head=-1
    for(let i=0;i<delta.length;){
      let n=1
      while(n<128&&delta[i+n]===delta[i])n++
      if(n>2){body.push(257-n,delta[i]);head=-1;i+=n;continue}
      if(head<0||body[head]===127){head=body.length;body.push(0)}
      else body[head]++
      body.push(delta[i++])
    }
    return body.length<bits.length?body:bits
  }
  if(width!==264||height!==400||crc32(cover)!==0xfc5671af)throw Error('sample artwork changed')
  let packet
  const invoke=window.mygo.call
  window.jacketReads=0
  window.mygo.call=async(method,hex,...rest)=>{
    if(method!=='Bridge.Frame'||!hex?.startsWith('44'))return invoke(method,hex,...rest)
    const q=Uint8Array.from(hex.match(/../g),b=>parseInt(b,16))
    const op=q[1],slot=q[3]
    const r=new Uint8Array(192)
    r.set([68,0,op,1])
    if(op===3){
      r[68]=r[69]=1
      r.set([files.length,0,1,1,1],79)
      word(r,8,54);word(r,84,746)
    }else if(op===12){
      r.set([files.length,0,files.length],4);word(r,8,746)
      files.forEach(([type,id,title,,size],i)=>{
        const text=enc(title),off=12+60*i
        r.set([type,id,text.length],off);word(r,off+4,size);r.set(text,off+8)
      })
    }else if(op===13){
      const [,,title,author,size,w,h,pixels]=files[slot]
      const name=enc(title),by=enc(author)
      if(q[2]!==20||q[12]!==1)throw Error('unexpected jacket negotiation')
      const body=packed(pixels,Math.ceil(w/8))
      packet=new Uint8Array(28+name.length+by.length+body.length)
      window.coverSize=packet.length
      packet.set(enc(body===pixels?'ICJ1':'ICJ2'));word(packet,4,54);word(packet,8,746)
      word(packet,12,slot);word(packet,16,size);word(packet,20,w+65536*h)
      packet.set([name.length,by.length],24)
      packet.set(name,28);packet.set(by,28+name.length);packet.set(body,28+name.length+by.length)
      word(r,8,packet.length);word(r,12,crc32(packet));window.jacketReads++
    }else if(op===8&&packet){
      const pos=new DataView(q.buffer).getUint32(4,true)
      r.set(q.slice(4,16),4);r.set(packet.subarray(pos,pos+176),16)
    }else if(op===10)packet=undefined
    else return invoke(method,hex,...rest)
    return Array.from(r,b=>b.toString(16).padStart(2,'0')).join('')
  }
}
