# /// script
# requires-python = ">=3.10"
# dependencies = ["Pillow>=10", "fonttools>=4.50"]
# ///
"""Prepare UTF-8 BOOK.TXT and its optional book-specific MiSans L3 cells.

Offline only. A supplied TTF or ZIP must be the unmodified Xiaomi release.
No stand-alone font is exported. Card data and the source book are never
modified. Run without --out for a dry run.
"""
from pathlib import Path
from collections import Counter
import argparse
import hashlib
import io
import re
import struct
import zipfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
SIZE = 2 * 1024 * 1024
CAP = 1024
L3 = '710bc52d40d01d8846254a095780bec95e2f39382500939e4536e4a999bdd844'


def native_extra():
    with (ROOT/'project/ap/ink_assets.inc').open('rb') as f:
        for line in f:
            if line.startswith(b'static const unsigned int extra_chars[]'):
                return set(map(int,re.findall(rb'\d+',line.partition(b'{')[2])))
    raise ValueError('找不到固件字形表。')


def font_file(file):
    if not file:
        raise ValueError('需要官方 MiSans L3 字体。请用 --font 指定 MiSans L3.ttf 或原始 ZIP。')
    if file.stat().st_size > 40*1024*1024:
        raise ValueError('请单独选择 MiSans L3 的官方 TTF 或压缩包。')
    raw = file.read_bytes()
    if zipfile.is_zipfile(io.BytesIO(raw)):
        with zipfile.ZipFile(io.BytesIO(raw)) as src:
            names = [it for it in src.infolist() if it.filename.split('/')[-1] in
                     ['MiSans L3.ttf','MiSans-L3.ttf'] and it.file_size <= 24*1024*1024]
            if len(names) != 1:
                raise ValueError('压缩包中无法确定 MiSans L3.ttf。')
            raw = src.read(names[0])
    if hashlib.sha256(raw).hexdigest() != L3:
        raise ValueError('请使用小米发布的 MiSans L3 Regular 1.000 原始文件。')
    return raw


def raster(fonts,cp):
    from PIL import Image
    for face in fonts:
        mask=face.getmask(chr(cp),mode='L')
        glyph=Image.frombytes('L',mask.size,bytes(mask))
        box=glyph.getbbox()
        if not box:
            return None
        w,h=box[2]-box[0],box[3]-box[1]
        if w>22 or h>22:
            continue
        canvas=Image.new('L',(24,24),0)
        canvas.paste(glyph.crop(box),((24-w)//2,(24-h)//2))
        cells=canvas.point(lambda v:255 if v>=102 else 0,'1').tobytes()
        if len(cells)==72 and any(cells):
            return cells
    return None


def rare_counts(raw):
    if not 1<=len(raw)<=SIZE:
        raise ValueError('文本不能为空，最大 2 MiB。')
    try:
        text=raw.decode('utf-8-sig')
    except UnicodeDecodeError as exc:
        raise ValueError('请先将书籍存为 UTF-8。') from exc
    if not text.strip() or any(ord(c)==127 or (ord(c)<32 and c not in '\r\n\t') for c in text):
        raise ValueError('请使用没有控制字符的普通文本。')
    def visible(c):
        u=ord(c)
        return not (c.isspace() or u in (0xad,0xfeff) or 0x200b<=u<=0x200f or
                    0x202a<=u<=0x202e or 0x2060<=u<=0x206f or 0xfe00<=u<=0xfe0f or
                    0xe0100<=u<=0xe01ef or 0x1f3fb<=u<=0x1f3ff)
    if not any(visible(c) for c in text):
        raise ValueError('文本中没有可见内容。')
    primary=native_extra()
    # The device supplies display-only aliases for CJK Compatibility
    # Ideographs Supplement with a matching primary BMP cell.
    import unicodedata
    def has_alias(cp):
        if 0x2f800<=cp<0x2fa1e:
            ch=unicodedata.normalize('NFC',chr(cp))
            return len(ch)==1 and (ord(ch) in primary or 0x3400<=ord(ch)<0x4db6 or 0x4e00<=ord(ch)<0x9ff0)
        return False
    rare=Counter(ord(c) for c in text if 0x20000<=ord(c)<=0x323af and ord(c) not in primary)
    return Counter({u:n for u,n in rare.items() if not has_alias(u)})


def supplement(raw,rare,font):
    if not rare:
        return b'',0
    from PIL import ImageFont
    from fontTools.ttLib import TTFont
    source=font_file(font)
    with TTFont(io.BytesIO(source)) as ft:
        supported=set(ft.getBestCmap())
    fonts=[ImageFont.truetype(io.BytesIO(source),size) for size in (22,21,20,19)]
    records={}
    # Prefer the most frequent eligible glyphs if an unusually long
    # dictionary or list of names exceeds the card's fixed memory budget.
    for cp in sorted(rare,key=lambda k:(-rare[k],k)):
        if cp in supported:
            tile=raster(fonts,cp)
            if tile:
                records[cp]=tile
        if len(records)>=CAP:
            break
    if not records:
        return b'',0
    body=bytearray(struct.pack('<8sIII',b'INKMI3\r\n',len(raw),zlib.crc32(raw),len(records)))
    for cp,tile in sorted(records.items()):
        chunk=struct.pack('<I72s',cp,tile)
        body+=chunk+struct.pack('<I',zlib.crc32(chunk))
    body+=struct.pack('<I',zlib.crc32(body))
    assert len(body)==24+80*len(records)
    return bytes(body),len(records)


def make_jacket(raw,title,author='',art=None):
    """ICV1 is an optional companion. Only 1-bit, aspect-fitted rows go
    to the device. Bind both a fast 512-byte probe and a full-body CRC."""
    def field(value,limit):
        value=value.strip()
        if any(ord(c)<32 or ord(c)==127 or c in '\u2028\u2029' for c in value):
            raise ValueError('书名和作者只能各用一行。')
        buf=value.encode('utf-8')
        if len(buf)>limit:raise ValueError(f'书名或作者太长，限 {limit} 字节。')
        return buf
    t=field(title,120);a=field(author,72)
    if not t:raise ValueError('请填写书名。')
    w=h=0;bits=b''
    if art:
        from PIL import Image,ImageOps
        with Image.open(art) as f:
            if f.width*f.height>24000000:raise ValueError('请选择不超过 2400 万像素的封面。')
            f=ImageOps.exif_transpose(f).convert('RGBA')
            k=min(384/f.width,400/f.height)
            w=max(1,min(384,int(f.width*k+0.5)))
            h=max(1,min(400,int(f.height*k+0.5)))
            paper=Image.new('RGB',f.size,'white')
            paper.paste(f,mask=f.getchannel('A'))
            bits=paper.convert('L').resize((w,h),Image.Resampling.LANCZOS).convert('1').tobytes()
    data=struct.pack('<IIIHHBBxx',len(raw),zlib.crc32(raw[:512]),zlib.crc32(raw),w,h,len(t),len(a))+t+a+bits
    return b'ICV1'+struct.pack('<I',zlib.crc32(data))+data

def prepare(src,font=None,dest=None,*,title=None,author='',cover=None):
    with src.open('rb') as f:
        raw=f.read(SIZE+1)
    rare=rare_counts(raw)
    jacket=make_jacket(raw,title or src.stem,author,cover) if (title or author or cover) else None
    if jacket:
        w,h=struct.unpack_from('<HH',jacket,20)
        print('BOOK.ICV',len(jacket),'B',f'{w} × {h}' if w else '文字封面')
    print(f'文本 {len(raw):,} B，固件主字库以外的扩展区汉字 {len(rare)} 种。')
    if rare and not font and not dest:
        print('可以添加 --font 核对 MiSans L3 覆盖情况。')
        return
    cells,n=supplement(raw,rare,font)
    if n:
        print(f'为本书生成 {n} 种补充字形，BOOK.MI3 共 {len(cells):,} B。')
    if len(rare)>n:
        print(f'仍有 {len(rare)-n} 种扩展区汉字无法补齐。卡片使用占位符。')
    if not dest:
        print('仅预检。使用 --out 指定一个新目录后才会生成文件。')
        return
    dest.mkdir(exist_ok=False)
    def new(name,data):
        with (dest/name).open('xb') as f:
            f.write(data)
        if (dest/name).read_bytes()!=data:
            raise OSError('导出校验失败。')
    new('BOOK.TXT',raw)
    if jacket:new('BOOK.ICV',jacket)
    if cells:
        new('BOOK.MI3',cells)
    print('请把生成的文件一起复制到 TF 根目录。修改原文后需重新制作。')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description='离线准备电子书，可选 MiSans L3 生僻字。')
    parser.add_argument('source',type=Path,help='UTF-8 TXT 文件')
    parser.add_argument('--font',type=Path,help='官方 MiSans L3 的原版 TTF 或 ZIP')
    parser.add_argument('--out',type=Path,help='新建此目录，不覆盖已有目录。不填只进行预检。')
    parser.add_argument('--title',help='书名，限 UTF-8 120 字节')
    parser.add_argument('--author',default='',help='作者，限 UTF-8 72 字节')
    parser.add_argument('--cover',type=Path,help='可选封面，等比完整显示')
    args=parser.parse_args()
    try:
        prepare(args.source,args.font,args.out,title=args.title,author=args.author,cover=args.cover)
    except FileExistsError:
        parser.error('输出目录已存在，请选用新目录。')
    except (OSError,ValueError,zipfile.BadZipFile) as exc:
        parser.error(str(exc))
    except ImportError:
        parser.error('请安装 Pillow 和 fonttools，或使用 uv run 运行本工具。')
