import {useLayoutEffect,useRef} from 'react'
import {drawBits} from './media'

type Graphic={w:number,h:number,pixels:Uint8Array}
export function BitmapView({art,alt='转换后的黑白图片'}:{art:Graphic,alt?:string}){
  const ref=useRef<HTMLCanvasElement>(null)
  const photo=art.w===480&&art.h===800
  useLayoutEffect(()=>{
    const el=ref.current!
    let lastW=0,lastH=0
    // Read layout space. The dialog's opening transform changes its visual
    // bounds by 5% without firing another ResizeObserver notification.
    let box={width:el.clientWidth,height:el.clientHeight}
    const paint=()=>{
      let width=art.w,height=art.h
      if(photo){
        if(!box.width||!box.height)return
        const scale=Math.min(1,Math.min(box.width/art.w,box.height/art.h)*window.devicePixelRatio)
        width=Math.max(1,Math.round(art.w*scale))
        height=Math.max(1,Math.round(art.h*scale))
      }
      if(lastW===width&&lastH===height)return
      drawBits(el,art.pixels,art.w,art.h,width,height)
      lastW=width;lastH=height
    }
    paint()
    if(!photo)return
    const resize=new ResizeObserver(([entry])=>{box=entry.contentRect;paint()})
    resize.observe(el)
    window.addEventListener('resize',paint)
    return ()=>{resize.disconnect();window.removeEventListener('resize',paint)}
  },[art,photo])
  return <canvas ref={ref} role="img" aria-label={alt} className={photo?'art photoProof':'art'}/>
}
