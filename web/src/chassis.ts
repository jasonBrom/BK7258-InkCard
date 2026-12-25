import * as T from 'three'
import {GLTFLoader} from 'three/examples/jsm/loaders/GLTFLoader.js'
import {RoundedBoxGeometry} from 'three/examples/jsm/geometries/RoundedBoxGeometry.js'
import model from './id62r.glb?url'

// ID62R, sourced from the checked print meshes. Geometry in the glTF is in
// metres. The bezel, panel and visible controls below use assembly mm.
async function shells(signal:AbortSignal){
  const response=await fetch(model,{signal})
  if(!response.ok)throw Error('外壳模型未加载')
  const {scene}=await new GLTFLoader().parseAsync(await response.arrayBuffer(),'')
  const items:T.BufferGeometry[]=[]
  scene.updateMatrixWorld(true)
  for(const key of ['Front','Rear']){
    const part=scene.getObjectByName(key)
    if(!(part instanceof T.Mesh))throw Error('ID62R 模型不完整')
    const g=part.geometry as T.BufferGeometry
    // Expand the quantized attributes before applying the transform.
    const copy=new T.BufferGeometry()
    for(const name of ['position','normal']){
      const src=g.getAttribute(name)
      const dst=new T.Float32BufferAttribute(new Float32Array(src.count*3),3)
      for(let i=0;i<src.count;i++)dst.setXYZ(i,src.getX(i),src.getY(i),src.getZ(i))
      copy.setAttribute(name,dst)
    }
    copy.setIndex(g.getIndex())
    copy.applyMatrix4(part.matrixWorld).scale(1000,1000,1000)
    items.push(copy)
    g.dispose()
    part.material.dispose()
  }
  return items
}

// Matte PA12. Sample in object space so the grain follows the case through a
// turn, including the lips of the strap opening and the cutouts in both halves.
function nylon(){
  const mat=new T.MeshStandardMaterial({color:0x393b3f,roughness:.91,metalness:0})
  mat.onBeforeCompile=s=>{
    s.vertexShader='varying vec3 mm;\n'+s.vertexShader.replace('#include <begin_vertex>',
      '#include <begin_vertex>\n mm = position;')
    s.fragmentShader=`
      varying vec3 mm;
      float grain(vec3 p) {
        vec3 q=fract(floor(p)*vec3(.1031,.1030,.0973));
        q+=dot(q,q.yzx+33.33);
        return fract((q.x+q.y)*q.z);
      }
    `+s.fragmentShader.replace('#include <color_fragment>',`
      #include <color_fragment>
      float wide=grain(mm*1.86);
      float fine=grain(mm*5.37);
      float visible=1.-smoothstep(.18,.72,length(fwidth(mm)));
      float contrast=mix(1.,.36,smoothstep(.11,.5,diffuseColor.g));
      diffuseColor.rgb*=1.+contrast*((wide-.5)*.21+(fine-.5)*(.22+visible*.60));
    `)
  }
  return mat
}

export async function chassis(host:HTMLDivElement,signal:AbortSignal){
  const canvas=document.createElement('canvas')
  if(!canvas.getContext('webgl2',{alpha:true,antialias:true}))throw Error('No WebGL2')
  const body=await shells(signal)
  signal.throwIfAborted()
  const render=new T.WebGLRenderer({canvas,alpha:true,antialias:true})
  render.setPixelRatio(Math.min(devicePixelRatio||1,2.25))
  render.outputColorSpace=T.SRGBColorSpace
  const scene=new T.Scene(),group=new T.Group()
  const camera=new T.PerspectiveCamera(29,1,1,700)
  scene.add(group)
  const mat=(color:number,r=.6,m=.05)=>new T.MeshStandardMaterial({color,roughness:r,metalness:m})
  const resin=nylon(),rim=mat(0x63635b),rubber=mat(0x171a1e,.86),chrome=mat(0xa6a9ac,.45,.42)
  const screen=new T.MeshBasicMaterial({color:0xe3e2da})
  const add=(geo:T.BufferGeometry,material:T.Material,x=0,y=0,z=0)=>{
    const mesh=new T.Mesh(geo,material)
    mesh.position.set(x,y,z)
    group.add(mesh)
    return mesh
  }
  const box=(w:number,h:number,d:number,r:number,material:T.Material,x:number,y:number,z:number)=>
    add(new RoundedBoxGeometry(w,h,d,2,r),material,x,y,z)
  body.forEach(g=>add(g,resin))
  box(62.37,105.33,.8,.08,rim,-.30,-1.165,2.65)
  add(new T.PlaneGeometry(55.68,92.8),screen,-.299,-4.694,3.06)
  // Simplified inserts behind the actual CAD apertures.
  box(66.37,62.98,.8,.15,rubber,-.30,19.5,1.45)
  box(65,61,3.15,.6,rubber,-.25,19.5,-.65)
  box(4.2,9.2,3.18,1.32,chrome,32.15,38.52,-.55)
  box(.2,8.35,2.67,1.1,rubber,34.2,38.52,-.55)
  box(.23,6.32,.58,.19,chrome,34.25,38.52,-.55)
  box(4.85,10.04,2.32,.41,rubber,33.53,15.82,-.09)
  for(let j=-4;j<=4;j++)box(.36,.46,2.14,.12,rubber,35.87,15.85+j,-.09)
  box(2.6,6.6,1.85,.36,rubber,-33.3,41,.6)
  box(2.8,14,2,.44,rubber,-32,1,-.35)
  for(const x of [-26.3,25.7])for(const y of [-57.7,57.3]){
    const bolt=add(new T.CylinderGeometry(1.66,1.66,1,24),chrome,x,y,-3.45)
    bolt.rotation.x=Math.PI/2
    for(const t of [0,Math.PI/2])box(1.95,.42,.14,.068,rubber,x,y,-3.96).rotation.z=t+.3
  }
  const mark=document.createElement('canvas')
  mark.width=192;mark.height=72
  const ink=mark.getContext('2d')!
  ink.font='500 62px sans-serif'
  ink.textAlign='center'
  ink.fillStyle='#181b1e'
  ink.fillText('NFC',96,58)
  const decal=new T.CanvasTexture(mark)
  decal.colorSpace=T.SRGBColorSpace
  const label=new T.MeshBasicMaterial({map:decal,transparent:true,opacity:.6,depthWrite:false})
  add(new T.PlaneGeometry(6.92,2.6),label,0,-3.7,-4.265).rotation.y=Math.PI
  scene.add(new T.HemisphereLight(0xf8fbff,0xd7dae1,1.32))
  const sun=new T.DirectionalLight(0xfff8ed,2.26);sun.position.set(-35,78,94);scene.add(sun)
  const fill=new T.DirectionalLight(0xe2edf9,1.34);fill.position.set(90,16,-66);scene.add(fill)
  const gloss=new T.DirectionalLight(0xfffffa,1.18);gloss.position.set(-76,18,-70);scene.add(gloss)
  function draw(){render.render(scene,camera)}
  const rot=(x=-.125,y=-.38,z=-.068)=>{group.rotation.set(x,y,z,'YXZ');draw()}
  function resize(){
    const w=Math.max(1,host.clientWidth),h=Math.max(1,host.clientHeight)
    camera.aspect=w/h
    camera.position.z=Math.max(286,208/camera.aspect)
    camera.updateProjectionMatrix()
    render.setSize(w,h,false);draw()
  }
  host.appendChild(canvas)
  const obs=new ResizeObserver(resize);obs.observe(host);resize();rot()
  return {
    rotate:rot,
    ivory(on:boolean){resin.color.setHex(on?0xe0dcd3:0x393b3f);draw()},
    update(img:HTMLCanvasElement){
      screen.map?.dispose()
      const texture=new T.CanvasTexture(img)
      texture.colorSpace=T.SRGBColorSpace
      texture.anisotropy=Math.min(8,render.capabilities.getMaxAnisotropy())
      screen.map=texture;screen.needsUpdate=true;draw()
    },
    dispose(){
      obs.disconnect()
      group.traverse(o=>{if(o instanceof T.Mesh)o.geometry.dispose()})
      for(const m of [resin,rim,rubber,chrome,screen,label,decal])m.dispose()
      screen.map?.dispose();render.dispose();canvas.remove()
    },
  }
}
