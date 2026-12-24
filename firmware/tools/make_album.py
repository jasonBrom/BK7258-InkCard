"""Make InkCard BKG1 prints or editable BKG4 files (firmware 4.0.5+)."""
from pathlib import Path
import argparse
from PIL import Image, ImageOps
import struct
import zlib

METHODS=('diffuse','bayer','atkinson','ink')

# Mirrors ink_halftone.h. Q4 coverage is kept in two short scanlines.
# tools/check-photo compares all output bytes to the three other renderers.
TAPS=(
    (9,3,1,4),(8,6,1,4),(8,6,1,4),(6,4,1,4),
    (6,7,2,4),(7,5,0,4),(5,5,1,8),(7,7,1,4),
    (6,7,2,8),(6,3,0,8),(5,4,1,13),(6,5,0,4),
    (7,4,0,4),(8,4,0,4),(6,5,0,4),(6,4,1,28),
)

def diffuse(source):
    bits=bytearray([255])*48000
    row=[0]*482
    for y in range(800):
        step=1 if not y%2 else -1
        phase=(0x9e3779b9*(y+1))&0xffffffff
        below=[0]*482
        for x in (range(480) if step>0 else range(479,-1,-1)):
            i=y*480+x
            v=source[i]
            k=x+1
            solid=v==0 or v==255
            black=v==0
            if not solid or row[k]:
                f,b,a,spread=TAPS[min(v,255-v)>>3]
                phase^=(phase<<13)&0xffffffff
                phase^=phase>>17
                phase^=(phase<<5)&0xffffffff
                pivot=128-spread+(((phase>>24)*spread)>>7)
                q=v*16+row[k]
                if not solid:black=q<16*pivot
                error=max(-2656,min(2656,q-(0 if black else 4080)))
                front=(error*f+8)>>4
                back=(error*b+8)>>4
                ahead=(error*a+8)>>4
                row[k+step]+=front
                below[k-step]+=back
                below[k]+=error-front-back-ahead
                below[k+step]+=ahead
            if black:bits[i>>3]&=~(128>>(i&7))
        row=below
    return bytes(bits)

def encode(pic,packed=False,method='diffuse'):
    if pic.size!=(480,800) or pic.mode!='L':raise ValueError('expected 480x800 luminance')
    if packed:
        # Same master as print.ts and Halftone.java. Carry sub-level
        # light between pixels without crossing the line-art threshold.
        source=pic.tobytes()
        levels=bytearray(len(source))
        for y in range(800):
            carry=((((y+1)*0x9e3779b9 & 0xffffffff)>>16)*17)>>16
            a=y*480
            row=range(a+479,a-1,-1) if y&1 else range(a,a+480)
            for i in row:
                v=source[i]
                q,carry=divmod(v+carry,17)
                levels[i]=(v+8)//17 if 119<v<136 else q
        payload=bytes([METHODS.index(method)+1,0,0,0])+bytes(a*16+b for a,b in zip(levels[::2],levels[1::2]))
        assert len(payload)==192004
        return struct.pack('<4sHHI',b'BKG4',480,800,zlib.crc32(payload))+payload
    if method!='diffuse':raise ValueError('select --packed to change the on-device method')
    payload=diffuse(pic.tobytes())
    assert len(payload)==48000
    return struct.pack('<4sHHI',b'BKG1',480,800,zlib.crc32(payload))+payload

def prepare(path,fit,packed=False,method='diffuse',contrast=100):
    with Image.open(path) as origin:
        src=ImageOps.exif_transpose(origin).convert("RGBA")
        paper=Image.new("RGB",src.size,"white")
        paper.paste(src,(0,0),src.getchannel("A"))
        src=paper.convert("L",(54/256,183/256,19/256,0))
        if fit:
            pic=ImageOps.pad(src,(480,800),method=Image.Resampling.LANCZOS,color=255)
        else:
            pic=ImageOps.fit(src,(480,800),method=Image.Resampling.LANCZOS)
        if contrast!=100:
            pic=pic.point([max(0,min(255,128+((i-128)*contrast+50)//100)) for i in range(256)])
        return encode(pic,packed,method)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("photos",nargs="+",type=Path)
    p.add_argument("--output",type=Path,required=True,help="FAT32 card root or staging folder")
    p.add_argument("--fit",action="store_true",help="Use white margins instead of a center crop")
    p.add_argument("--packed",action="store_true",help="Preserve 16 brightness levels for on-card adjustments")
    p.add_argument("--method",choices=METHODS,default=METHODS[0],help="Default method for --packed")
    p.add_argument("--contrast",type=int,default=100,help="Contrast in percent, 50..200")
    a=p.parse_args()
    if not 50<=a.contrast<=200:p.error("--contrast expects 50..200")
    if a.method!='diffuse' and not a.packed:p.error("--method requires --packed")
    a.output.mkdir(parents=True,exist_ok=True)
    taken={v.name.upper() for v in a.output.iterdir()}
    names=[f'IMG{i:03d}.BIN' for i in range(1,100) if f'IMG{i:03d}.BIN' not in taken]
    if len(names)<len(a.photos):p.error("Not enough empty image slots (001-099)")
    for src,dst in zip(a.photos,names):
        data=prepare(src,a.fit,a.packed,a.method,a.contrast)
        with (a.output/dst).open('xb') as file:
            file.write(data)
        print(src.name,'->',dst)
if __name__=='__main__': main()
