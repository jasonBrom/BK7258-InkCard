"""Make InkCard BKG1 prints or editable BKG4 files (firmware 4.0.5+)."""
from pathlib import Path
import argparse
from PIL import Image, ImageOps
import struct
import zlib

METHODS=('diffuse','bayer','atkinson','ink')

def encode(pic,packed=False,method='diffuse'):
    if pic.size!=(480,800) or pic.mode!='L':raise ValueError('expected 480x800 luminance')
    if packed:
        table=bytes((i+8)//17 for i in range(256))
        levels=pic.tobytes().translate(table)
        payload=bytes([METHODS.index(method)+1,0,0,0])+bytes(a*16+b for a,b in zip(levels[::2],levels[1::2]))
        assert len(payload)==192004
        return struct.pack('<4sHHI',b'BKG4',480,800,zlib.crc32(payload))+payload
    if method!='diffuse':raise ValueError('select --packed to change the on-device method')
    mono=pic.convert('1',dither=Image.Dither.FLOYDSTEINBERG)
    payload=mono.tobytes()
    assert len(payload)==48000
    return struct.pack('<4sHHI',b'BKG1',480,800,zlib.crc32(payload))+payload

def prepare(path,fit,packed=False,method='diffuse',contrast=100):
    with Image.open(path) as origin:
        src=ImageOps.exif_transpose(origin).convert("RGBA")
        paper=Image.new("RGB",src.size,"white")
        paper.paste(src,(0,0),src.getchannel("A"))
        src=paper.convert("L",(54/256,183/256,19/256,0)) if packed else paper.convert("L")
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
