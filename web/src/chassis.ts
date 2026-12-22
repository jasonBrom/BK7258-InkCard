import * as T from 'three'
import {RoundedBoxGeometry} from 'three/examples/jsm/geometries/RoundedBoxGeometry.js'

// ID10 reference envelope, millimetres. Visible parts only. This mesh
// is for interaction and carries neither print tolerances nor electronics.
function round(x:number,y:number,w:number,h:number,r:number) {
  const p=new T.Shape()
  const x1=x-w/2,x2=x+w/2,y1=y-h/2,y2=y+h/2
  p.moveTo(x1+r,y1);p.lineTo(x2-r,y1);p.quadraticCurveTo(x2,y1,x2,y1+r)
  p.lineTo(x2,y2-r);p.quadraticCurveTo(x2,y2,x2-r,y2)
  p.lineTo(x1+r,y2);p.quadraticCurveTo(x1,y2,x1,y2-r)
  p.lineTo(x1,y1+r);p.quadraticCurveTo(x1,y1,x1+r,y1);p.closePath()
  return p
}
export function chassis(host:HTMLDivElement){
  const canvas=document.createElement('canvas')
  if(!canvas.getContext('webgl2',{alpha:true,antialias:true}))throw Error('No WebGL2')
  const render=new T.WebGLRenderer({canvas,alpha:true,antialias:true})
  render.setPixelRatio(Math.min(devicePixelRatio||1,2.25))
  render.outputColorSpace=T.SRGBColorSpace
  const scene=new T.Scene()
  const group=new T.Group()
  const camera=new T.PerspectiveCamera(29,1,1,700)
  scene.add(group)
  const mat=(color:number,r=.6,m=.05)=>new T.MeshStandardMaterial({color,roughness:r,metalness:m})
  const resin=mat(0xf8f9fa,.46,.06),back=mat(0x505661),joint=mat(0x414855),rim=mat(0x7a8186),slot=mat(0x14181b)
  const chrome=mat(0xbfc4cd,.45,.40)
  const screen=new T.MeshBasicMaterial({color:0xe9e9e4})
  const add=(geo:T.BufferGeometry,material:T.Material,x=0,y=0,z=0)=>{
    const mesh=new T.Mesh(geo,material);mesh.position.set(x,y,z);group.add(mesh)
    return mesh
  }
  const box=(w:number,h:number,d:number,r:number,material:T.Material,x:number,y:number,z:number)=>
    add(new RoundedBoxGeometry(w,h,d,3,r),material,x,y,z)
  const shell=(front:boolean,depth:number,bevel:number,z:number,material:T.Material)=>{
    const p=round(0,0,70-2*bevel,125-2*bevel,5-bevel)
    p.holes.push(round(0,56.9,22+2*bevel,3.6+2*bevel,1.8+bevel))
    if(front)p.holes.push(round(0,-4.25,56.4+2*bevel,94+2*bevel,.7+bevel))
    add(new T.ExtrudeGeometry(p,{depth:depth-2*bevel,curveSegments:12,bevelThickness:bevel,
      bevelSize:bevel,bevelSegments:5,steps:1}),material,0,0,z+bevel)
  }
  shell(false,4.9,.68,-5.1,back)
  shell(false,.3,.08,-.2,joint)
  shell(true,5,.68,.1,resin)
  box(58,96,.4,.3,rim,0,-4.25,3.86)
  add(new T.PlaneGeometry(56.05,93.42),screen,0,-4.25,4.09)
  // A sliver of contact shadow under the bezel.
  box(56.1,.52,.06,.03,joint,0,42.25,4.17)
  for(let i=0;i<5;i++)box(.15,1.95,4,.05,slot,-35,28-3.75*i,.55)
  box(.15,13.6,4,.06,rim,-35,-2,.12)
  box(1.8,9.3,3.9,.82,mat(0xffed00,.47),-35.24,-2,.12)
  box(.25,11.5,2.2,.1,slot,35,-23,-.5)
  box(.28,10.4,3.85,.13,chrome,35,13,0)
  box(.3,9.25,3,.14,slot,35.1,13,0)
  box(.32,7.3,.88,.15,chrome,35.2,13,0)
  for(let i=0;i<6;i++)box(1.3,10+i*.2,.25,.1,joint,-6+i*2.4,-44,-5.08)
  scene.add(new T.HemisphereLight(0xf8fbff,0xd7dae1,1.46))
  const sun=new T.DirectionalLight(0xfffcf6,2.1);sun.position.set(-35,78,94);scene.add(sun)
  const fill=new T.DirectionalLight(0xe2edf9,.89);fill.position.set(90,16,-66);scene.add(fill)
  const gloss=new T.DirectionalLight(0xfffffa,.80);gloss.position.set(-76,18,-70);scene.add(gloss)
  function draw(){render.render(scene,camera)}
  const rot=(x=-.125,y=.38,z=-.068)=>{group.rotation.set(x,y,z,'YXZ');draw()}
  function resize(){
    const w=Math.max(1,host.clientWidth),h=Math.max(1,host.clientHeight)
    camera.aspect=w/h
    camera.position.z=Math.max(284,206/camera.aspect)
    camera.updateProjectionMatrix()
    render.setSize(w,h,false);draw()
  }
  host.appendChild(canvas)
  const obs=new ResizeObserver(resize);obs.observe(host);resize();rot()
  return {
    rotate:rot,
    update(img:HTMLCanvasElement){
      screen.map?.dispose()
      const texture=new T.CanvasTexture(img)
      texture.colorSpace=T.SRGBColorSpace;texture.anisotropy=Math.min(8,render.capabilities.getMaxAnisotropy())
      screen.map=texture;screen.needsUpdate=true;draw()
    },
    dispose(){
      obs.disconnect()
      group.traverse(o=>{if(o instanceof T.Mesh)o.geometry.dispose()})
      for(const m of [resin,back,joint,rim,slot,chrome,screen])m.dispose()
      screen.map?.dispose();render.dispose();canvas.remove()
    },
  }
}
