"""Offline one-bit strike generation. The panel receives exactly two levels."""
from functools import lru_cache
import numpy as np
from PIL import Image

S=8

@lru_cache(maxsize=128)
def lattice(n):
    offsets=np.arange(-3,4,dtype=int)
    steps=offsets[:,None]-offsets[None,:]
    penalty=(offsets[None,:]**2*1.6+steps**2*1.55).astype(np.float32)
    penalty[np.abs(steps)>3]=1e6
    sites=np.arange(n+1)[:,None]*S+offsets[None,:]
    sites[0,:]=0
    sites[-1,:]=n*S
    return sites,penalty

def grid(edge,n):
    """Align dominant stems while keeping neighbouring sample widths close."""
    sites,penalty=lattice(n)
    edge=np.convolve(edge,[1,2,3,4,5,4,3,2,1],mode='same')
    energy=-edge[sites]
    dist=np.full(7,1e7)
    dist[3]=0
    path=np.zeros_like(sites)
    for j in range(1,n+1):
        scores=dist[:,None]+penalty
        path[j]=scores.argmin(axis=0)
        dist=scores.min(axis=0)+energy[j]
    cuts=np.zeros(n+1,dtype=int)
    choice=3
    for j in range(n,0,-1):
        cuts[j]=sites[j,choice]
        choice=path[j,choice]
    return cuts

def reduce_ink(src,hint=True,threshold=119):
    h,w=(x//S for x in src.shape)
    if hint:
        a=src.astype(np.int16)
        ex=np.pad(np.abs(np.diff(a,axis=1)).sum(axis=0)/(255*S),1)
        ey=np.pad(np.abs(np.diff(a,axis=0)).sum(axis=1)/(255*S),1)
        x=grid(ex,w);y=grid(ey,h)
        b=np.add.reduceat(np.add.reduceat(a,y[:-1],axis=0),x[:-1],axis=1)
        counts=np.diff(y)[:,None]*np.diff(x)[None,:]
        raw=b>=counts*threshold
    else:
        raw=src.reshape(h,S,w,S).mean(axis=(1,3))>=threshold
    # All catalogue cells have an explicit gutter. Latin half-cells
    # share one spare column per advance (right aligned to the grid).
    raw[[0,-1],:]=False
    raw[:,0]=False
    if w*2!=h:raw[:,-1]=False
    return np.packbits(raw,axis=1).tobytes()

def strike(c,style,px,w,h,font,baseline=None,threshold=119):
    if c in ' \u3000\u00a0':return bytes((w+7)//8*h)
    f=font(style,round(px*S))
    mask,offset=f.getmask2(c,mode='L',anchor='ls')
    im=Image.frombytes('L',mask.size,bytes(mask))
    b=im.getbbox()
    if not b:raise ValueError(('empty',c))
    im=im.crop(b)
    half=w*2==h
    iw=min((w-(1 if half else 2))*S,im.width);ih=min((h-2)*S,im.height)
    if iw!=im.width or ih!=im.height:im=im.resize((iw,ih),Image.Resampling.LANCZOS)
    ox=max(S,(w*S-iw)//2)
    oy=(h*S-ih)//2
    if baseline is not None:oy=min((h-1)*S-ih,max(S,round(baseline*S)+offset[1]+b[1]))
    if c=='₂':oy=min((h-1)*S-ih,oy+h*S//6)
    img=Image.new('L',(S*w,S*h))
    img.paste(im,(ox,oy))
    raw=reduce_ink(np.asarray(img),True,threshold)
    if not any(raw):
        raw=reduce_ink(np.asarray(img),False,64)
    if not any(raw):
        raise ValueError(('empty strike',hex(ord(c)),w,h))
    return raw
