"""Generate InkCard 3.x one-bit UI font resources from the official MiSans TTFs.

Point --fonts at MiSans/ttf from https://hyperos.mi.com/font/zh/download/
No font or font installer is downloaded by this script. Use the supplied
generated resources for an ordinary build. Regeneration needs Pillow and
fontTools. Both the normal and dense glyph paths inspect full ink extents.
"""
import argparse,hashlib,json,io,re
from pathlib import Path
from PIL import Image, ImageFont, ImageDraw
from fontTools.ttLib import TTFont
from compress_font import pack,data,native_stream,load_probs,digit_stream,latin_stream
folder=Path(__file__).resolve().parent
ap=folder.parent/"project/ap"
HASH={
    'Medium':'b03e98374e971594b0b7a9706d0704241f76e1b88556cdda79c5039ef8a638d1',
    'Demibold':'209bc982dda59dc05f6dda1c6145b91dea8fd24a28f903fe7f009313b06dc8e3',
}
cli=argparse.ArgumentParser(description=__doc__)
cli.add_argument('--fonts',required=True,type=Path)
cli.add_argument('--labels-only',action='store_true')
cli.add_argument('--refit',type=Path,help='Path to the optional glyph_fit.cpp executable')
args=cli.parse_args()
source={style:(args.fonts/('MiSans-'+style+'.ttf')).read_bytes() for style in HASH}
for key,b in source.items():
    if hashlib.sha256(b).hexdigest()!=HASH[key]:raise SystemExit('Unexpected MiSans file '+key)
cmap=TTFont(io.BytesIO(source['Medium'])).getBestCmap()
loaded={}
def font(style,px):
    if (style,px) not in loaded:
        loaded[style,px]=ImageFont.truetype(io.BytesIO(source[style]),px,layout_engine=ImageFont.Layout.BASIC)
    return loaded[style,px]
# Text and punctuation are positioned using a common writing baseline.
# Use at least a one-pixel gutter. Shrink only when actual ink overhangs.
def cell(ch,style,px,w,h,threshold=105,gutter=1):
    if ch in ' \u3000\u00a0':return bytes((w+7)//8*h)
    for size in range(px,3,-1):
        f=font(style,size)
        mask,offset=f.getmask2(ch,mode='L',anchor='ls')
        im=Image.frombytes('L',mask.size,bytes(mask))
        bx=im.getbbox()
        if not bx:raise ValueError(('empty',hex(ord(ch))))
        iw,ih=bx[2]-bx[0],bx[3]-bx[1]
        if iw<=w-2*gutter and ih<=h-2*gutter:break
    else:raise ValueError(('unfit',ch))
    ox=(w-iw)//2
    oy=(h-ih)//2
    if ord(ch)<128 or ch in "，。、；：！？“”‘’《》（）,.!?;:…+-/%°℃·；％":
        baseline=20 if h==24 else round(.82*h)
        if h==112:baseline=94
        oy=min(h-ih-gutter,max(gutter,baseline+offset[1]+bx[1]))
    if ch=='₂':oy=min(h-ih-gutter,oy+h//5)
    assert gutter<=ox<=w-iw-gutter and gutter<=oy<=h-ih-gutter
    ink=Image.new('L',(w,h),0)
    ink.paste(im.crop(bx),(ox,oy))
    raw=ink.point(lambda k:255 if k>=threshold else 0,'1').tobytes()
    if not any(raw):raise ValueError(('thin',ch,size))
    return raw

def labels():
    # System labels use separate optical sizes. Arbitrary book characters
    # and chats use the full, compressed 24 px face. No installed fonts.
    ui="".join(p.read_text(encoding='utf-8') for p in sorted(ap.iterdir())
        if p.suffix in ('.inc','.h','.c') and p.stat().st_size < 160000)
    texts=re.findall(r'"([^"\n]*[\u3400-\u9fff][^"\n]*)"',ui)
    cn=sorted(set(c for c in ''.join(texts)+'℃°％Ω—·…' if ord(c)>127 and ord(c) in cmap and ord(c)<=65535))
    # Additional Latin cells use full vertical extent and are selected
    # by exact size. No on-device sampling of decimal points or stems.
    probs=load_probs(ap/"ink_assets.inc")
    meta={}
    numbers='0123456789.-+/%'
    with (ap/'mi_labels.inc').open('w',encoding='ascii',newline='\n') as f:
        f.write('/* MiSans. See licenses/MiSans.txt. */\n')
        f.write('static const unsigned short label_chars[] = {'+','.join(str(ord(c))for c in cn)+'};\n')
        # Direct one-bit strikes. The common UI face stays separate from prose.
        for size,px in [(20,18),(22,20),(24,22),(28,26),(32,29)]:
            style='Demibold'
            bits=b''.join(cell(c,style,px,size,size,106 if size<=24 else 108) for c in cn)
            meta[str(size)]=dict(glyphs=len(cn),sha256=hashlib.sha256(bits).hexdigest())
            f.write(native_stream(bits,size,probs))
        meta['latin']={}
        for size,style,chars in [(16,'Demibold',range(32,127)),(20,'Demibold',range(32,127)),(22,'Demibold',range(32,127)),
                                 (24,'Demibold',range(32,127)),(28,'Demibold',range(32,127)),(32,'Demibold',range(32,127)),
                                 (40,'Demibold',map(ord,numbers)),(44,'Demibold',map(ord,numbers))]:
            w=size//2
            bits=bytearray()
            for cp in chars:
                ch=chr(cp)
                source=cell(ch,style,round(size*(.87 if size==44 else .82)),size,size,96)
                im=Image.frombytes('1',(size,size),source)
                b=im.getbbox()
                if b:
                    gray=im.crop((b[0],0,b[2],size)).convert('L')
                    if gray.width>w-1:
                        gray=gray.resize((w-1,size),Image.Resampling.LANCZOS)
                    out=Image.new('L',(w,size),0)
                    out.paste(gray,((w-gray.width)//2,0))
                    piece=out.point(lambda k:255 if k>=96 else 0,'1').tobytes()
                    assert any(piece),(size,ch)
                    bits.extend(piece)
                else:bits.extend(bytes((w+7)//8*size))
            meta['latin'][str(size)]=dict(size=len(bits),sha256=hashlib.sha256(bits).hexdigest())
            f.write(latin_stream(size,bits))
    (folder/'misans-native.json').write_bytes((json.dumps(meta,indent=2)+'\n').encode())
    print('UI native faces',len(cn))
def main():
    if args.labels_only:
        labels()
        return
    # Extra characters are sorted for binary search on device.
    extra=sorted(c for c in cmap if c>=160 and not (0x3400<=c<0x4db6 or 0x4e00<=c<0x9ff0)
                 and not (0x2000<=c<=0x200f or c in (0xad,0x115f,0x1160,0x2028,0x2029,0x202f,0x205f,0x2060,0xfeff))
                 and font('Medium',22).getmask(chr(c)).getbbox())
    if 0x3000 not in extra:extra.append(0x3000);extra.sort()
    chars=list(range(32,127))+extra+list(range(0x4e00,0x9ff0))+list(range(0x3400,0x4db6))
    assert all(k in cmap for k in chars) and len(chars)<65535
    body=bytearray()
    for c in chars:
        body.extend(cell(chr(c),'Medium',20 if c<128 else 22,24,24,104))
    digits=b''.join(cell(ch,'Demibold',105,72,112,120) for ch in '0123456789.-')
    out=ap/'ink_assets.inc'
    temp=ap/'ink_assets.tmp'
    with temp.open('w',encoding='ascii',newline='\n') as f:
        f.write("/* Text rendered with MiSans. See licenses/MiSans.txt. */\n")
        from compress_font import plates
        for name,buf in plates(folder):f.write(data('pic_'+name,buf))
        f.write('static const unsigned int extra_chars[] = {'+','.join(map(str,extra))+'};\n')
        f.write(digit_stream(digits))
        f.write(data('glyphs',body))
    pack(temp,temp,args.refit)
    temp.replace(out)
    labels()
    # Compatibility helper for the small legacy diagnostics only.
    tiny=bytearray()
    for c in range(128):
        if c<33 or c>=127:tiny.extend(bytes(8));continue
        b=cell(chr(c),'Demibold',7,8,8,67,0)
        tiny.extend(int(f'{x:08b}'[::-1],2) for x in b)
    (ap/'mi_micro.inc').write_bytes(data("mi_micro",tiny).encode())
    check=dict(face='MiSans',sources=HASH,count=len(chars),extra=len(extra),bytes=len(body),
        bitmap_sha256=hashlib.sha256(body).hexdigest(),digits_sha256=hashlib.sha256(digits).hexdigest(),
        missing_in_main_font=['U+9FF0–U+9FFF','U+4DB6–U+4DBF'])
    (folder/'misans.json').write_bytes((json.dumps(check,indent=2)+'\n').encode())
    print(len(chars),'characters',len(extra),'extras',out.stat().st_size,'source bytes')
if __name__=='__main__':main()
