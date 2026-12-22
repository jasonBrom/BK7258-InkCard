"""Generate an optional three-chapter reader fixture using only Python.

The OPF manifest is deliberately out of reading order. Each chapter has 45
numbered paragraphs so the text and the order can be checked after conversion.
The resulting EPUB is never included in the firmware.
"""
from pathlib import Path
from zipfile import ZipFile, ZIP_STORED, ZIP_DEFLATED
import argparse


def write(src):
    with ZipFile(src,'x',ZIP_DEFLATED,compresslevel=8) as z:
        z.writestr('mimetype','application/epub+zip',ZIP_STORED)
        z.writestr('META-INF/container.xml','''<?xml version="1.0"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
 <rootfiles><rootfile full-path="book/main.opf" media-type="application/oebps-package+xml"/></rootfiles>
</container>''')
        z.writestr('book/main.opf','''<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="2.0" unique-identifier="uid">
 <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
 <dc:title>山间漫步</dc:title><dc:creator>山岚实验室</dc:creator>
 <dc:language>zh-CN</dc:language><dc:identifier id="uid">urn:uuid:297e334a-0885-4b1b-9ca4-081c0bcba2e4</dc:identifier>
 </metadata><manifest>
 <item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>
 <item id="end" href="t/末章.xhtml" media-type="application/xhtml+xml"/>
 <item id="a" href="t/one.xhtml" media-type="application/xhtml+xml"/>
 <item id="b" href="t/two.xhtml" media-type="application/xhtml+xml"/></manifest>
 <spine toc="ncx"><itemref idref="a"/><itemref idref="b"/><itemref idref="end"/></spine></package>''')
        chapters = ['第一章 松风', '第二章 水声', '第三章 归途']
        paths=['one.xhtml','two.xhtml','末章.xhtml']
        nav=''.join(f'<navPoint id="p{i}" playOrder="{i}"><navLabel><text>{title}</text></navLabel><content src="t/{path}"/></navPoint>' for i,(path,title) in enumerate(zip(paths,chapters),1))
        z.writestr('book/toc.ncx','''<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1"><head><meta name="dtb:uid" content="urn:uuid:297e334a-0885-4b1b-9ca4-081c0bcba2e4"/></head><docTitle><text>山间漫步</text></docTitle><navMap>'''+nav+'</navMap></ncx>')
        lines=['树梢缓缓摇动，阳光在地面拼出斑驳的形状。松针从窄路铺到远处，松鼠站在石头上，手里捧着一颗松果。','石缝间传来潺潺水声。一片枯叶顺流漂下，绕过长满青苔的石头，慢慢消失在桥墩背后。','走到山脚，天边只剩最后一抹晚霞。背后是渐渐沉入夜色的群峰，面前是刚刚亮起的几盏灯。']
        for i,(path,title,line) in enumerate(zip(paths,chapters,lines)):
            content=''.join(f'<p>INK{i+1}{j:03d} · {line} <em>Wind &amp; Light</em>。</p>' for j in range(45))
            z.writestr('book/t/'+path,f'<?xml version="1.0" encoding="UTF-8"?><html xmlns="http://www.w3.org/1999/xhtml"><head><title>{title}</title><style>p {{ margin: 1em; }}</style></head><body><h1>{title}</h1>{content}</body></html>')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description='生成《山间漫步》三章阅读测试文件')
    cli.add_argument('output', type=Path, nargs='?', default=Path('山间漫步.epub'))
    args = cli.parse_args()
    if args.output.suffix.lower() != '.epub':
        cli.error('请选择 .epub 文件名')
    try:
        write(args.output)
    except FileExistsError:
        cli.error('文件已存在，请另选一个名字')
    print(args.output, args.output.stat().st_size, 'bytes')
