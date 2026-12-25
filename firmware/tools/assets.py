"""Generate InkCard one-bit UI font resources from the official MiSans TTFs.

Point --fonts at MiSans/ttf from https://hyperos.mi.com/font/zh/download/
No font or font installer is downloaded by this script. Use the supplied
generated resources for an ordinary build. Regeneration needs Pillow and
NumPy and fontTools. Both the normal and dense glyph paths inspect full ink extents.
"""
import argparse,hashlib,json,io,re
from pathlib import Path
from PIL import Image, ImageFont, ImageDraw
from fontTools.ttLib import TTFont
from ink_grid import strike
from compress_font import ZONES,pack,compress,encode,data,native_stream,load_probs,digit_stream,latin_stream
folder=Path(__file__).resolve().parent
ap=folder.parent/"project/ap"
HASH={
    'Medium':'b03e98374e971594b0b7a9706d0704241f76e1b88556cdda79c5039ef8a638d1',
    'Demibold':'209bc982dda59dc05f6dda1c6145b91dea8fd24a28f903fe7f009313b06dc8e3',
}
cli=argparse.ArgumentParser(description=__doc__)
cli.add_argument('--fonts',required=True,type=Path)
cli.add_argument('--labels-only',action='store_true')
cli.add_argument('--art',action='store_true',help='Rebuild artwork from original local PNG sources instead of retaining the shipped images')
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

def glyph(ch,style,px,size):
    base = round(.82*size) if ord(ch)<128 or ch in "，。、；：！？“”‘’《》（）,.!?;:…+-/%°℃·％" else None
    return strike(ch,style,px,size,size,font,base,115 if size<=24 else 119)

def reader_face(probs,meta,ui):
    """Common reading glyphs at native 32 and 36 px, with 24 px universal fallback."""
    cells=set(ui+'，。？！「」《》：；、·（）‘’“”…—【】')
    # GB 2312 level 1, in code-point order on the card.
    for row in range(0xb0,0xd8):
        for col in range(0xa1,0xff):
            c=bytes((row,col)).decode('gb2312',errors='ignore')
            if c and ord(c) in cmap:cells.add(c)
    chars=sorted(c for c in cells if ord(c) in cmap)
    with (ap/'mi_reading.inc').open('w',encoding='ascii',newline='\n') as f:
        f.write('/* MiSans. See licenses/MiSans.txt. */\n')
        f.write('static const unsigned short prose_chars[]={'+','.join(str(ord(c))for c in chars)+'};\n')
        for size,px in ((32,30),(36,34)):
            stream=bytearray()
            offsets=[0]
            raw=hashlib.sha256()
            for ch in chars:
                tile=glyph(ch,'Medium',px,size)
                raw.update(tile)
                stream.extend(encode(tile,size,probs))
                offsets.append(len(stream))
            meta['reader'+str(size)]=dict(glyphs=len(chars),sha256=raw.hexdigest())
            index='prose_index' if size==32 else 'prose36_index'
            if size==36:f.write(data('zone36',ZONES[size]))
            f.write('static const unsigned int '+index+'[]={'+','.join(map(str,offsets))+'};\n')
            f.write(data('prose'+str(size),stream))
            print('Reading',size,'px',len(chars),'cells,',len(stream)+4*len(offsets),'bytes')

def headline_faces(meta):
    # Size-specific strikes for the most common large headings. Each entry
    # is addressed directly, without a second decompression or a scaled stem.
    repertoire = {
        36:'一另城市的面中临习书偏关到动化卡变启失学对已度开待忘快慢手找持授接时景未本机权核气波温湿点热片码确移等籍络续缓网背认记语败过连通速配阻降音下刷在小显智样正翻读采阅集页扫描封存相册',
        40:'下中准到原声备始待接散数景校检气测热等背试读近阻降音异常采集稳定值传感器校打开就绪设置',
        48:'°功置能设封面暂无载入书籍气体识别',
        56:'功能设置',64:'山岚小智中键'}
    keys=[];offsets=[];bits=bytearray()
    for h,chars in repertoire.items():
        ascii='0123456789-./%+'+('CDEIMOadknr' if h==36 else 'CPhakIndr' if h in (48,56) else '')
        for ch in sorted(set(chars+ascii)):
            if ord(ch) not in cmap:continue
            keys.append((h<<16)+ord(ch));offsets.append(len(bits))
            if ord(ch)<128:
                bits.extend(strike(ch,'Demibold',.85*h,h//2,h,font,round(.82*h),119))
            else:
                bits.extend(glyph(ch,'Demibold',h*.92,h))
    assert len(bits)<65536
    with (ap/'mi_titles.inc').open('w',encoding='ascii',newline='\n')as f:
        f.write('/* MiSans. See licenses/MiSans.txt. */\n')
        f.write('static const unsigned int title_keys[]={'+','.join(map(str,keys))+'};\n')
        f.write('static const unsigned short title_offset[]={'+','.join(map(str,offsets+[len(bits)]))+'};\n')
        f.write(data('title_bits',bits))
    meta['headings']=dict(glyphs=len(keys),size=len(bits),sha256=hashlib.sha256(bits).hexdigest())
    print('Headers',len(keys),'cells,',len(bits)+6*len(keys)+2,'bytes')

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
            bits=b''.join(glyph(c,style,px+.5,size) for c in cn)
            meta[str(size)]=dict(glyphs=len(cn),sha256=hashlib.sha256(bits).hexdigest())
            f.write(native_stream(bits,size,probs))
        meta['latin']={}
        for size,style,chars in [(16,'Demibold',range(32,127)),(20,'Demibold',range(32,127)),(22,'Demibold',range(32,127)),
                                 (24,'Demibold',range(32,127)),(26,'Demibold',range(32,127)),
                                 (28,'Demibold',range(32,127)),(30,'Demibold',range(32,127)),
                                 (32,'Demibold',range(32,127)),(34,'Demibold',range(32,127)),
                                 (36,'Demibold',range(32,127)),
                                 (40,'Demibold',map(ord,numbers)),(44,'Demibold',map(ord,numbers))]:
            w=size//2
            bits=bytearray()
            for cp in chars:
                ch=chr(cp)
                bits.extend(strike(ch,style,size*(.87 if size>=40 else .83),
                                  w,size,font,round(.82*size),112 if size<=20 else 118))
            meta['latin'][str(size)]=dict(size=len(bits),sha256=hashlib.sha256(bits).hexdigest())
            f.write(latin_stream(size,bits))
    headline_faces(meta)
    reader_face(probs,meta,''.join(cn))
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
        body.extend(glyph(chr(c),'Medium',20 if c<128 else 22.5,24))
    digits=b''.join(strike(ch,'Demibold',105,72,112,font,94,120) for ch in '0123456789.-')
    out=ap/'ink_assets.inc'
    temp=ap/'ink_assets.tmp'
    middle='static const unsigned int extra_chars[] = {'+','.join(map(str,extra))+'};\n'+digit_stream(digits)
    if args.art:
        from compress_font import plates
        with temp.open('w',encoding='ascii',newline='\n') as f:
            f.write("/* Text rendered with MiSans. See licenses/MiSans.txt. */\n")
            for name,buf in plates(folder):f.write(data('pic_'+name,buf))
            f.write(middle)
            f.write(data('glyphs',body))
        pack(temp,temp,args.refit)
    else:
        art,marker,_=out.read_text('ascii').partition('static const unsigned int extra_chars[]')
        assert marker and 'pic_uplink[' in art
        temp.write_bytes((art+middle+compress(body,95+len(extra),args.refit)).encode('ascii'))
    temp.replace(out)
    labels()
    # Compatibility helper for the small legacy diagnostics only.
    tiny=bytearray()
    for c in range(128):
        if c<33 or c>=127:tiny.extend(bytes(8));continue
        b=cell(chr(c),'Demibold',7,8,8,67,0)
        tiny.extend(int(f'{x:08b}'[::-1],2) for x in b)
    (ap/'mi_micro.inc').write_bytes(data("mi_micro",tiny).encode())
    from zlib import crc32
    digest=0
    for k in range(0,len(body),72):
        digest=(digest*1664525&0xffffffff)^crc32(body[k:k+72])
    check=dict(aggregate_crc32=f'{digest:08x}',face='MiSans',sources=HASH,count=len(chars),extra=len(extra),bytes=len(body),
        bitmap_sha256=hashlib.sha256(body).hexdigest(),digits_sha256=hashlib.sha256(digits).hexdigest(),
        missing_in_main_font=['U+9FF0–U+9FFF','U+4DB6–U+4DBF'])
    (folder/'misans.json').write_bytes((json.dumps(check,indent=2)+'\n').encode())
    print(len(chars),'characters',len(extra),'extras',out.stat().st_size,'source bytes')
if __name__=='__main__':main()
