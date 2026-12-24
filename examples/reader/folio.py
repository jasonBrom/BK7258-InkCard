"""Create an optional three-chapter EPUB 3 with an original monochrome or grayscale cover.

Requires Python 3.8+ only. Writes a new file and never replaces an existing book.
This small fixture is not installed by the firmware.
"""
import argparse
from math import sin
from pathlib import Path
from struct import pack
from xml.sax.saxutils import escape
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED, ZIP_STORED
from zlib import compress, crc32

TITLE, AUTHOR = "雾线以北", "山岚手记"
CHAPTERS = [
    ("第一章　回潮", [
        "第一趟船把一只空木箱从镇上送来。箱子上写着灯塔的旧地址，邮戳印在一条泛蓝的纸带上。等我找到刀子，渡船已经绕过岬角，只剩一线白浪。",
        "木箱里有股松脂味。我往外抖了抖，掉下半截铅笔，还有一张纸，纸被潮气粘在了箱底。上面画着一座小岛，北岸用蓝铅笔涂了一层又一层。",
        "爷爷认得这幅图。他把纸拿到窗口，指给我看那片蓝色里的三个小点。那是三块礁石，退潮时能从这里一直走到旧塔。",
        "他说，走的时候带块表。海水漫过最小的石头，就得往回走。"
    ]),
    ("第二章　守灯人", [
        "午后起了雾。走到第二块礁石，我听见有人在哼一支没有尽头的曲子。调子从高处下来，一路跌进脚边的石缝。",
        "塔门开着，唱歌的人坐在楼梯上修收音机。他把一排螺钉按长短摆在搪瓷盘里，见我捧着那张纸，问我箱子是不是还在。",
        "我点头。他递来一摞白纸，每张纸上都画着同一座岛。第一张画于五十年前，最后一张的日期是昨天。北岸的海水从纸的下沿一点一点涨了上来。",
        "最上面那张还没有画完。他推开小窗，让我听雾里的声音。原来我一路听见的曲子，是风穿过窗上两颗松了的钉子。"
    ]),
    ("第三章　归航", [
        "水已经碰到最小的那块石头了。我抱着图纸赶回岸边，把鞋倒过来，各倒出一撮细沙。爷爷在廊下等我，身边摆着那只木箱。",
        "我们把图摊在桌上，沿着塔顶那个小黑点一张张对齐。我低头翻动纸角，礁石在指尖明灭，像是看了一场很短的潮汐。",
        "第二天雾散了，船长把木箱搬上甲板，问这回该往哪里送。爷爷说，送到镇上那所小学吧。箱子里还剩一点空地方，够孩子们接着画。",
        "我把那半截铅笔放进去，在箱盖上添了行小字。下次来的时候，请从北边的窗子看看海。"
    ]),
]


def jacket():
    """A two-ink woodcut. PNG rows start with a filter byte; white is one."""
    w, h = 264, 400
    rows = [bytearray(1+w//8) for _ in range(h)]
    def mark(x, y, white=True):
        if 0 <= x < w and 0 <= y < h:
            mask = 128 >> (x % 8)
            if white:
                rows[y][1+x//8] |= mask
            else:
                rows[y][1+x//8] &= ~mask
    def rect(x0, x1, y0, y1, white=True):
        for y in range(y0,y1):
            for x in range(x0,x1):
                mark(x,y,white)
    # Moon, two headlands, broken trail of light on the sea.
    for y in range(h):
        for x in range(w):
            if y < 238:
                moon=(x-108)**2+(y-154)**2 < 94**2
                sky=y < 222 - max(0,94-x)*.38 + 5*sin(x*.065)+3*sin(.21*x)
                cut=(y in (112,113) and x<64 or y in (124,125) and x<44)
                if moon and sky and not cut:
                    mark(x,y)
                if (13*x+37*y+x*y)%2621==110 and y<125:
                    mark(x,y)
            else:
                k=(y-238)//6
                top=238+k*6
                center=98+int(12*sin(k*23.7))
                length=int(72-1.65*k+16*sin(k*2.25))
                if abs(x-center)<length and y-top<3 and (x+7*k)%43>4:
                    mark(x,y)
                if y-top==0 and (x+11*k)%91<27:
                    mark(x,y)
            # Keeper's rock, stepped and ridged.
            bank=317-.42*x+8*sin(.054*x)+3*sin(.29*x)+20*max(0,1-x*.02)
            if y>=bank:
                mark(x,y,False)
                if 7<y-bank<10 and x%67>25:
                    mark(x,y)
    # Lantern cone cut through the sky, then the tower's dark contour.
    for x in range(172,264):
        half=2+(x-172)//6
        rect(x,x+1,91-half,91+half)
    for y in range(112,259):
        half=14+(y-112)//14
        rect(156-half,157+half,y,y+1,False)
        if (y+8)//25%2:
            rect(160-half,155,y,y+1)
        rect(156,158,y,y+1)
    for y in range(68,84):
        half=(y-68)*5//4
        rect(156-half,157+half,y,y+1,False)
    rect(155,158,58,74)
    rect(141,172,80,113,False)
    rect(138,175,81,84)
    for x in (145,154,163):
        rect(x,x+5,86,98)
    rect(135,178,102,106,False)
    rect(136,177,109,112,False)
    for x in range(137,178,8):
        rect(x,x+2,105,110,False)
    for y in (134,184):
        rect(146,150,y,y+9,False)
    # Gulls above the shore and navigation ticks at the lower edge.
    for cx,cy,size in ((62,148,11),(91,131,8),(94,166,6)):
        for dx in range(-size,size+1):
            y=cy-int(sin(abs(dx)*2.5/size)*size*.45)
            rect(cx+dx,cx+dx+1,y,y+2,False)
    rect(18,246,368,370)
    for x in range(18,247,19):
        rect(x,x+2,361 if x%57==18 else 365,369)
    def chunk(tag,data):
        return pack(">I",len(data))+tag+data+pack(">I",crc32(tag+data))
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",pack(">IIBBBBB",w,h,1,0,0,0,0))+
            chunk(b"IDAT",compress(b"".join(rows),9))+chunk(b"IEND",b""))


def write(path, *, gray=False):
    cover=Path(__file__).with_name("north.png").read_bytes() if gray else jacket()
    with ZipFile(path,"x") as z:
        def add(name,data,method=ZIP_DEFLATED):
            info=ZipInfo(name,date_time=(2026,1,1,0,0,0))
            info.create_system=0  # Same ZIP metadata on the build host and on Windows.
            z.writestr(info,data,compress_type=method)
        add("mimetype","application/epub+zip",ZIP_STORED)
        add("META-INF/container.xml",'''<?xml version="1.0" encoding="UTF-8"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
  <rootfiles><rootfile full-path="OPS/book.opf" media-type="application/oebps-package+xml"/></rootfiles>
</container>''')
        add("OPS/art/light.png",cover,ZIP_STORED)
        manifest, spine, links = [], [], []
        def page(name,heading,body):
            add("OPS/"+name,f'''<?xml version="1.0" encoding="UTF-8"?>
<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops" xml:lang="zh-CN">
<head><title>{escape(heading)}</title></head><body>{body}</body></html>''')
        for i,(title,paragraphs) in enumerate(CHAPTERS,1):
            name=f"light{i}.xhtml"
            manifest.append(f'<item id="part{i}" href="{name}" media-type="application/xhtml+xml"/>')
            spine.append(f'<itemref idref="part{i}"/>')
            links.append(f'<li><a href="{name}">{escape(title)}</a></li>')
            page(name,title,f"<h1>{escape(title)}</h1>"+"".join(f"<p>{escape(p)}</p>" for p in paragraphs))
        page("contents.xhtml","目录",'<nav epub:type="toc"><h1>目录</h1><ol>'+"".join(links)+"</ol></nav>")
        add("OPS/book.opf",f'''<?xml version="1.0" encoding="UTF-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="uid">
  <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
    <dc:identifier id="uid">urn:uuid:5590861e-4e52-46d6-b404-a92b22552e05</dc:identifier>
    <dc:title>{TITLE}</dc:title><dc:creator>{AUTHOR}</dc:creator><dc:language>zh-CN</dc:language>
    <meta property="dcterms:modified">2026-01-01T00:00:00Z</meta>
  </metadata>
  <manifest>
    <item id="nav" href="contents.xhtml" properties="nav" media-type="application/xhtml+xml"/>
    <item id="art" href="art/light.png" properties="cover-image" media-type="image/png"/>
    {"".join(manifest)}
  </manifest>
  <spine>{"".join(spine)}</spine>
</package>''')


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gray",action="store_true",help="Use the tonal cover from the display comparison")
    parser.add_argument("destination",nargs="?",type=Path)
    args=parser.parse_args()
    default=TITLE+("-灰阶测试" if args.gray else "")+".epub"
    write(args.destination or Path(default),gray=args.gray)
