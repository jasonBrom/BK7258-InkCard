"""Convert photos into the exact 1-bit format read by the InkCard frame."""
from pathlib import Path
import argparse
from PIL import Image, ImageOps
import struct
import zlib

def prepare(path,fit):
    with Image.open(path) as origin:
        src=ImageOps.exif_transpose(origin).convert("RGBA")
        paper=Image.new("RGB",src.size,"white")
        paper.paste(src,(0,0),src.getchannel("A"))
        src=paper.convert("L")
        if fit:
            pic=ImageOps.pad(src,(480,800),method=Image.Resampling.LANCZOS,color=255)
        else:
            pic=ImageOps.fit(src,(480,800),method=Image.Resampling.LANCZOS)
        mono=pic.convert('1',dither=Image.Dither.FLOYDSTEINBERG)
        payload=mono.tobytes()
        assert len(payload)==48000
        return struct.pack('<4sHHI',b'BKG1',480,800,zlib.crc32(payload))+payload

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("photos",nargs="+",type=Path)
    p.add_argument("--output",type=Path,required=True,help="FAT32 card root or staging folder")
    p.add_argument("--fit",action="store_true",help="Use white margins instead of a center crop")
    a=p.parse_args()
    a.output.mkdir(parents=True,exist_ok=True)
    taken={v.name.upper() for v in a.output.iterdir()}
    names=[f'IMG{i:03d}.BIN' for i in range(1,100) if f'IMG{i:03d}.BIN' not in taken]
    if len(names)<len(a.photos):p.error("Not enough empty image slots (001-099)")
    for src,dst in zip(a.photos,names):
        data=prepare(src,a.fit)
        with (a.output/dst).open('xb') as file:
            file.write(data)
        print(src.name,'->',dst)
if __name__=='__main__': main()
