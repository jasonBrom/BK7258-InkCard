"""Build the board reader with the matching SDK codecs and run generated books.

Run from anywhere with SDK_DIR pointing to the BK7258 SDK. Only temporary
files are used. No card, external downloads or publisher content required.
"""
from pathlib import Path
import argparse, io, os, re, struct, subprocess, sys, tempfile, zipfile, zlib

here=Path(__file__).resolve().parent
ap=here.parent/'project/ap'
sys.path.insert(0,str(here.parent/'tools'))
from prepare_reader import stage
from camera import check_camera, four_fields

def png_chunk(kind,body):
    return struct.pack('>I',len(body))+kind+body+struct.pack('>I',zlib.crc32(kind+body))

def jacket(filter_id=0,indexed=False):
    """Left half black, right half white or transparent. Split IDAT stream."""
    chunk=png_chunk
    data=b'\x89PNG\r\n\x1a\n'
    data+=chunk(b'IHDR',struct.pack('>IIBBBBB',16,12,1 if indexed else 8,3 if indexed else 6,0,0,0))
    if indexed:
        data+=chunk(b'PLTE',bytes(6))+chunk(b'tRNS',bytes([255,0]))
        pixels=b'\0\0\xff'*12
    else:
        row=bytes([0,0,0,255])*8+bytes([255,255,255,255])*8
        pixels=bytearray()
        prev=bytes(len(row))
        for _ in range(12):
            pixels.append(filter_id)
            for i,x in enumerate(row):
                a,b,c=row[i-4] if i>=4 else 0,prev[i],prev[i-4] if i>=4 else 0
                paeth=min([a,b,c],key=lambda n:abs(n-(a+b-c)))
                pixels.append((x-[0,a,b,(a+b)//2,paeth][filter_id])&255)
            prev=row
    d=zlib.compress(pixels)
    return data+chunk(b'IDAT',d[:7])+chunk(b'IDAT',d[7:])+chunk(b'IEND',b'')

def archive(members,*,stored=False):
    f=io.BytesIO()
    with zipfile.ZipFile(f,'w',zipfile.ZIP_STORED if stored else zipfile.ZIP_DEFLATED) as z:
        for name,item in members.items():
            if name=='mimetype':z.writestr(name,item,zipfile.ZIP_STORED)
            else:z.writestr(name,item)
        z.comment=b'InkCard'
    return f.getvalue()

def epub(cover=None,lock=False,stored=False):
    parts={
        'mimetype':'application/epub+zip',
        'META-INF/container.xml':'<container><rootfiles><rootfile full-path="OEBPS/pkg/file.opf" media-type="application/oebps-package+xml"/></rootfiles></container>',
        'OEBPS/pkg/file.opf':'''<package xmlns:dc="http://purl.org/dc/elements/1.1/" version="3.0">
        <metadata><dc:title>雪线 &amp; 风</dc:title><dc:creator>山岚</dc:creator></metadata>
        <manifest><item id="b" href="../book/B.xhtml" media-type="application/xhtml+xml"/>
        <item id="a" href="../book/A%201.xhtml" media-type="application/xhtml+xml"/>
        <item id="c" href="cover.png" media-type="image/png" properties="cover-image"/></manifest>
        <spine><itemref idref="a"/><itemref idref="b"/></spine></package>''',
        'OEBPS/book/B.xhtml':'<html><body><h2>尾声</h2><p>路标&#x3002;</p></body></html>',
        'OEBPS/book/A 1.xhtml':'<html><head><title>invisible</title></head><body><h1>开始</h1><script>ignored</script><p>云 &amp; 海</p></body></html>'
    }
    if cover:parts['OEBPS/pkg/cover.png']=cover
    if lock:parts['META-INF/encryption.xml']='<encryption><CipherReference URI="OEBPS/book/B.xhtml"/></encryption>'
    return archive(parts,stored=stored)

def palm(plain,*,version=6,compression=1,locked=False,body=None,cover_tag=None):
    """Minimal big-endian PDB, one unencrypted text record."""
    h=bytearray(256 if version else 16)
    struct.pack_into('>HHIHHHH',h,0,compression,0,len(plain),1,4096,int(locked),0)
    if version:
        h[16:20]=b'MOBI'
        for pos,value in [(20,240),(24,2),(28,65001),(36,version),(108,0xffffffff),(248,0xffffffff),(252,0xffffffff)]:
            struct.pack_into('>I',h,pos,value)
    if cover_tag:
        struct.pack_into('>I',h,108,2)
        struct.pack_into('>I',h,128,64)
        h+=struct.pack('>4sIIIII',b'EXTH',24,1,cover_tag,12,0)
        pdb=bytearray(104)
        pdb[60:68]=b'BOOKMOBI'
        struct.pack_into('>HIIIIII',pdb,76,3,104,0,104+len(h),1,104+len(h)+len(plain),2)
        return pdb+h+plain+jacket()
    pdb=bytearray(96)
    pdb[60:68]=b'BOOKMOBI' if version else b'TEXtREAd'
    struct.pack_into('>HIIII',pdb,76,2,96,0,96+len(h),1)
    return pdb+h+(body if body is not None else plain)

def compile_reader(folder,sdk,san):
    codec=folder/'codec'
    stage(codec,sdk)
    cc=[os.environ.get('CC','gcc'),'-std=c11','-O1','-g','-DZ_SOLO','-DBOOK_HOST_TEST','-I'+str(codec),'-I'+str(ap)]
    if san:cc+=['-no-pie','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-sanitize-recover=all']
    subprocess.run([*cc,'-c',*sorted(codec.glob('*.c'))],cwd=folder,check=True)
    subprocess.run([*cc,'-Wall','-Wextra','-Werror','-c',*sorted((ap/'reader').glob('*.c'))],cwd=folder,check=True)
    objs=sorted(folder.glob('*.o'))
    subprocess.run([*cc,here/'test_documents.c',*objs,'-o',folder/'reader'],cwd=folder,check=True)
    return cc,objs

def windows(folder):
    subprocess.run([folder/'reader','virtual.txt','maximum'],cwd=folder,timeout=50,check=True)
    def joined(name,data):
        f=folder/name
        f.write_bytes(data)
        result=subprocess.check_output([folder/'reader',f,'windows'],cwd=folder,timeout=40)
        count,peak=map(int,result.split())
        print('PASS',name,'parts',count,'max UTF-8 window',peak)
        return (folder/'joined.bin').read_bytes()
    text=('流星🌟'*1000000+'\r\n下一页\r\n'*70000).encode()
    assert joined('long.txt',text)==text
    size=192*1024
    split=b'a'*(size-1)+b'\r\n'+b'b'*(size-2)+'庭院'.encode()+b'x'
    assert joined('cuts.md',split)==split
    chapters=96
    data={'mimetype':'application/epub+zip',
          'META-INF/container.xml':'<container><rootfiles><rootfile full-path="pkg.opf" media-type="application/oebps-package+xml"/></rootfiles></container>'}
    manifest=spine=''
    expected=[]
    for i in range(chapters):
        manifest+=f'<item id="c{i}" href="{i}.xhtml" media-type="application/xhtml+xml"/>'
        spine+=f'<itemref idref="c{i}"/>'
        line=f'第{i}节'+'风从海上来'*5800
        data[f'{i}.xhtml']=f'<html><body><p>{line}</p></body></html>'
        expected.append(line)
    data['pkg.opf']=f'<package><manifest>{manifest}</manifest><spine>{spine}</spine></package>'
    assert joined('long.epub',archive(data)).decode().splitlines()==expected

def navigation(folder):
    def inspect(suffix,data):
        path=folder/('links.'+suffix)
        path.write_bytes(data)
        return subprocess.check_output([folder/'reader',path,'navigation'],
                                       cwd=folder,timeout=25).decode().splitlines()
    def make(nav,kind):
        tag='properties="nav" media-type="application/xhtml+xml"' if kind=='html' else 'media-type="application/x-dtbncx+xml"'
        return archive({
            'mimetype':'application/epub+zip',
            'META-INF/container.xml':'<container><rootfiles><rootfile full-path="book.opf" media-type="application/oebps-package+xml"/></rootfiles></container>',
            'book.opf':f'<package><manifest><item id="toc" href="toc/menu.{kind}" {tag}/>'
                       '<item id="first" href="text/a.xhtml" media-type="application/xhtml+xml"/>'
                       '<item id="last" href="text/b.xhtml" media-type="application/xhtml+xml"/>'
                       '</manifest><spine toc="toc"><itemref idref="first"/><itemref idref="last"/></spine></package>',
            f'toc/menu.{kind}':nav,
            'text/a.xhtml':'<html><body><p>A'+('z'*196608)+'</p></body></html>',
            'text/b.xhtml':'<html><body><p>X</p><h2 id="s2">B end</h2></body></html>'})
    html='<nav epub:type="toc"><ol><li><a href="../text/a.xhtml">开篇</a></li><li><a href="../text/b.xhtml#s%32"><span>尾声</span></a></li><li><a href="https://example.org/">ignore</a></li></ol></nav>'
    ncx='<ncx><navMap><navPoint><navLabel><text>开篇</text></navLabel><content src="../text/a.xhtml"/><navPoint><navLabel><text>尾声</text></navLabel><content src="../text/b.xhtml#s2"/></navPoint></navPoint></navMap></ncx>'
    for body,kind in [(html,'html'),(ncx,'ncx')]:
        r=inspect('epub',make(body,kind))
        assert r[1:3]==['0:开篇::A','1:尾声:s2:-'] and r[4:]==['0:开篇::-','1:尾声:s2:B'],r
    assert inspect('epub',make('<nav>','html'))==['0:0:0::','1:0:0::']
    assert inspect('epub',make(html.replace('s%32','bad'),'html'))[-1]=='1:尾声:bad:-'
    many='<nav role="doc-toc">'+'<a href="../text/a.xhtml">A</a>'*390+'</nav>'
    assert inspect('epub',make(many,'html'))[0]=='0:384:1::'
    r=inspect('docx',archive({'docProps/core.xml':'<cp:coreProperties><dc:title>手记</dc:title><dc:creator>林</dc:creator></cp:coreProperties>',
        'word/document.xml':'<w:document><w:body><w:p><w:t>A</w:t><w:br w:type="page"/><w:t>B</w:t></w:p></w:body></w:document>'}))
    assert r==['0:1:0:手记:林','0:::B'],r
    for suffix,version in [('mobi',6),('azw3',8)]:
        r=inspect(suffix,palm(b'<html><body>A<mbp:pagebreak/>B</body></html>',version=version))
        assert r[1:]==['0:::B'],r
    r=inspect('html','<html><head><title>雨</title><meta name="author" content="夏"/></head><body>A</body></html>'.encode())
    assert r==['0:0:0:雨:夏'],r
    r=inspect('fb2',b'<FictionBook><description><title-info><author><first-name>L</first-name><last-name>Xu</last-name></author></title-info></description><body><p>A</p></body></FictionBook>')
    assert r==['0:0:0::L Xu'],r
    print('PASS EPUB 2/3 multi-window navigation, broken targets and cap, DOCX, Kindle breaks, HTML and FB2 metadata')

def run(folder):
    windows(folder)
    navigation(folder)
    count=0
    def read(suffix,data,*,error=0,interrupt=False,layout=(0,0)):
        nonlocal count
        count+=1
        path=folder/('书.'+suffix)
        path.write_bytes(data)
        p=subprocess.run([folder/'reader',path,'interrupt' if interrupt else 'normal'],cwd=folder,
                         stdout=subprocess.PIPE,check=True,timeout=30)
        status,n,w,h=map(int,p.stdout.split())
        assert status==error,(count,suffix,status,error)
        if error:return
        assert layout==(w,h),(count,suffix,w,h,layout)
        text=(folder/'text').read_bytes()
        assert len(text)==n and text
        return text.decode('utf8')

    for kind,encoding in [('txt','gbk'),('TXT','utf-16'),('md','utf-8'),('markdown','utf-8-sig')]:
        assert '第一章 归来' in read(kind,'第一章 归来\n山路。'.encode(encoding),interrupt=True)
    assert 'Café' in read('html',b'<p>Caf&#233;</p>')
    assert '星空' in read('htm','<body><p>星空</p></body>'.encode('gbk'))
    fb=read('fb2','<FictionBook><description><book-title>行记</book-title></description><body><section><title><p>山雨</p></title><p>返程</p></section></body><binary>ZHVtbXk=</binary></FictionBook>'.encode())
    assert '返程' in fb and 'ZHVtbXk=' not in fb
    word=archive({'word/document.xml':'''<w:document xmlns:w="test"><w:body><w:p>
        <w:pPr><w:pStyle w:val="Heading1"/></w:pPr><w:r><w:t>雪线</w:t></w:r></w:p>
        <w:p><w:del><w:t>old text</w:t></w:del><w:r><w:t>山脚</w:t></w:r><w:r><w:t>有雨</w:t></w:r></w:p>
        </w:body></w:document>'''})
    s=read('docx',word,interrupt=True)
    assert '雪线' in s and '山脚有雨' in s and 'old text' not in s
    for i in range(6):
        s=read('EPUB',epub(jacket(i%5,i==5),stored=i==2),interrupt=i==1,layout=(384,288))
        assert '云 & 海' in s and 'invisible' not in s and 'ignored' not in s
        assert s.index('开始')<s.index('尾声')<s.index('路标。')
        assert (folder/'cover').read_bytes()==(bytes(24)+b'\xff'*24)*288
        assert (folder/'title').read_text('utf8')=='雪线 & 风'
        assert (folder/'author').read_text('utf8')=='山岚'
    with zipfile.ZipFile(io.BytesIO(epub(jacket()))) as zipped:
        parts={k:zipped.read(k) for k in zipped.namelist()}
    opf='OEBPS/pkg/file.opf'
    base=parts[opf].replace(b' properties="cover-image"',b'').replace(b'cover.png',b'wind.png')
    parts['OEBPS/pkg/wind.png']=parts.pop('OEBPS/pkg/cover.png')
    parts[opf]=base.replace(b'</metadata>',b'<meta name="cover" content="c"/></metadata>')
    read('epub',archive(parts),layout=(384,288))
    parts[opf]=base.replace(b'</package>',b'<guide><reference type="cover" href="../pages/front.xhtml#id"/></guide></package>')
    for wrapper in (b'<html><body><img src="../pkg/wind.png"/></body></html>',b'<svg><image xlink:href="../pkg/wind.png"/></svg>'):
        parts['OEBPS/pages/front.xhtml']=wrapper
        read('epub',archive(parts),layout=(384,288),interrupt=True)
    for link in (b'../../../../wind.png',b'https://example.org/wind.png',b'front.xhtml',b''):
        parts['OEBPS/pages/front.xhtml']=b'<img src="'+link+b'"/>'
        read('epub',archive(parts))
    parts[opf]=base.replace(b'wind.png',b'Cover.png')
    parts['OEBPS/pkg/Cover.png']=parts.pop('OEBPS/pkg/wind.png')
    read('epub',archive(parts),layout=(384,288))
    read('docx',archive({'word/document.xml':b'<w:document><w:body><w:p><w:t>Library</w:t></w:p></w:body></w:document>','docProps/thumbnail.png':jacket()}),layout=(384,288))
    assert '路标' in read('epub',epub(jacket()[:-3]+b'xxx'))
    # Exercise directory records wholly in, crossing, and outside the
    # aligned tail. Padding is never referenced by the spine or manifest.
    def padded(records):
        buf=io.BytesIO(epub(jacket()))
        with zipfile.ZipFile(buf,'a',zipfile.ZIP_STORED) as z:
            z.comment=b''
            z.writestr('unused',bytes(3*1024*1024))
            for i in range(records):z.writestr(f'padding/{i}',b'')
        raw=buf.getvalue()
        assert raw[-22:-18]==b'PK\x05\x06' and raw[-2:]==bytes(2)
        return raw
    small=padded(0)
    def commented(raw,comment):
        return raw[:-2]+struct.pack('<H',len(comment))+comment
    def cost(data):
        path=folder/'cost.epub'
        path.write_bytes(data)
        values=subprocess.check_output([folder/'reader',path,'previewcost'],cwd=folder,timeout=30)
        return tuple(map(int,values.split()))
    baseline=cost(small)
    assert max(baseline[0],baseline[2])<8192,baseline
    assert '尾声' in read('epub',small,interrupt=True,layout=(384,288))
    assert '尾声' in read('epub',commented(small,b'*'),layout=(384,288))
    many=padded(160)
    assert '尾声' in read('epub',many,interrupt=True,layout=(384,288))
    assert max(cost(many)[::2])<16384
    # Position the EOCD two bytes before the sector boundary, so its
    # signature itself straddles the two reads.
    off=len(small)-22
    align=(510-off)%512
    boundary=bytearray(small[:off]+bytes(align)+small[off:])
    assert (len(boundary)-22)%512==510
    assert '尾声' in read('epub',commented(boundary,bytes(4090)),interrupt=True,layout=(384,288))
    longest=commented(small,b'PK\x05\x06'+bytes(65531))
    assert '尾声' in read('epub',longest,interrupt=True,layout=(384,288))
    read('epub',longest[:-1],error=4)
    read('epub',bytes(22),error=4)
    read('docx',bytes.fromhex('d0cf11e0a1b11ae1')+bytes(4200),error=5)
    print(f'PASS ZIP comment 0/1/4090/65535, split directory, 3 MiB filler: preview {baseline[0]} B in {baseline[1]} reads, warm text {baseline[2]} B in {baseline[3]} reads')
    read('epub',epub(lock=True),error=5)
    read('epub',epub(stored=True).replace(b'ignored',b'altered'),error=4)
    read('epub',epub()[:-35],error=4)
    read('epub',archive({'mimetype':'application/epub+zip'}),error=4)
    body='<html><body><h1>书页</h1><p>山间清风</p></body></html>'.encode()
    for kind,v in [('mobi',6),('azw',6),('azw3',8),('prc',6)]:
        assert '山间清风' in read(kind,palm(body,version=v),interrupt=True)
    for v in (6,8):
        for tag in (201,202):
            read('mobi' if v==6 else 'azw3',palm(body,version=v,cover_tag=tag),layout=(384,288),interrupt=True)
    print('PASS jacket-only metadata, EPUB 2/3, XHTML and SVG image references, DOCX thumbnail, MOBI and KF8 EXTH 201/202')
    assert '山间清风' in read('pdb',palm('山间清风'.encode(),version=0))
    assert 'abcabc X' in read('pdb',palm(b'abcabc X',version=0,compression=2,body=b'abc\x80\x18\xd8'))
    read('azw3',palm(body,version=8,locked=True),error=5)
    read('mobi',palm(body)[:-7],error=4)
    read('txt',b'A'*(4*1024*1024+1),error=3)
    read('txt',b'',error=8)
    # Source-frequency checkerboard, deliberately out of band for a 2:1
    # reduction. Nearest-neighbour would collapse it to a single endpoint.
    def gray_image(width,height,pixels):
        return (b'\x89PNG\r\n\x1a\n'+png_chunk(b'IHDR',struct.pack('>IIBBBBB',width,height,8,0,0,0,0))
                +png_chunk(b'IDAT',zlib.compress(pixels))+png_chunk(b'IEND',b''))
    pattern=(b'\0'+b'\0\xff'*384+b'\0'+b'\xff\0'*384)*400
    read('epub',epub(gray_image(768,800,pattern)),layout=(384,400))
    assert (folder/'tone').read_bytes()==b'\x88'*(384*200)
    flat=(folder/'cover').read_bytes()
    ink=1-sum(byte.bit_count() for byte in flat)/(384*400)
    assert .42<ink<.52,ink
    # A straight ordered screen is identical at every fourth row. The
    # modulated error diffuser must not leave that grid on solid gray.
    diff=sum((a^b).bit_count() for a,b in zip(flat,flat[4*48:]))/(384*396)
    assert diff>.2,diff
    assert set((folder/'solid').read_bytes())=={255}
    # Gradients at a non-integer scale retain both endpoints. All rows of
    # the pure black/white version must agree and have only one boundary.
    row=b'\0'+bytes((i*255)//836 for i in range(837))
    read('epub',epub(gray_image(837,951,row*951)),layout=(352,400))
    small=(folder/'solid').read_bytes()
    assert small==small[:22]*217
    line=''.join(format(v,'08b') for v in small[:22])[:173]
    assert line=='0'*line.count('0')+'1'*line.count('1') and 81<=line.index('1')<=92,line
    # Distinct source and destination aspect ratios test partial JPEG MCUs
    # and EXIF transforms across strip boundaries, including rotations.
    for i,key in enumerate(['0123','1032','3210','2301','0213','2031','3120','1302'],1):
        size=(384,256) if i<=4 else (267,400)
        # Exercise the same cancellable cover path for baseline JPEG,
        # a rotated strip and a stored member exceeding a single TF read.
        cover=four_fields(i,768,512)
        if i==6:cover+=b'\0'*32768
        read('epub',epub(cover,stored=i==6),layout=size,interrupt=i in (1,6))
        plane=(folder/'tone').read_bytes()
        w,h=size
        indices=[y*w+x for y in (h//5,h*4//5) for x in (w//5,w*4//5)]
        # A single cached nibble may round up or down. In a constant
        # field the row accumulator preserves the mean over 17 pixels.
        def tone(k):
            return ((plane[k//2]>>(4*(k%2)))&15)*17
        levels=[sum(tone(k+x) for x in range(-8,9))/17 for k in indices]
        assert all(abs(level-[32,96,152,208][int(z)])<6 for level,z in zip(levels,key)),(i,levels)
    print(f'PASS filtered covers, checkerboard ink {ink:.3f}, four-row residual {diff:.3f}, 8 JPEG transforms, binary and legacy thumbnails')

    # The full repository also includes an optional, reproducible EPUB.
    # Validate the embedded cover byte-for-byte, not just the dimensions.
    sample=here.parents[1]/'examples/reader/folio.py'
    if sample.is_file():
        path=folder/'lighthouse.epub'
        subprocess.run([sys.executable,'-B',sample,path],check=True,timeout=20)
        with zipfile.ZipFile(path) as z:
            info=z.infolist()[0]
            assert info.filename=='mimetype' and not info.compress_type and z.testzip() is None
            png=z.read('OPS/art/light.png')
            assert png[12:16]==b'IHDR' and png[24:26]==bytes([1,0]) and png[37:41]==b'IDAT'
            rows=zlib.decompress(png[41:41+int.from_bytes(png[33:37],'big')])
            assert len(rows)==400*34 and not any(rows[::34])
        text=read('epub',path.read_bytes(),layout=(264,400),interrupt=True)
        assert text.index('回潮')<text.index('守灯人')<text.index('归航')
        assert (folder/'title').read_text('utf8')=='雾线以北'
        assert (folder/'author').read_text('utf8')=='山岚手记'
        assert (folder/'cover').read_bytes()==b''.join(rows[i+1:i+34] for i in range(0,len(rows),34))
        print('PASS lighthouse EPUB: 3 chapters and 105600 exact pixels')
    pairs=[line.split() for line in (folder/'reuse.tsv').read_text().splitlines()]
    assert len(pairs)>=12 and all(int(a)>int(b) for _,a,b in pairs)
    print(f'PASS {len(pairs)} cached covers, equal text and metadata, fewer source bytes on every open')
    print(f'PASS {count} book cases, spine & entities, 5 PNG filters, indexed alpha, UTF-16, GBK, Word, FB2, PalmDOC, MOBI, KF8, truncation, encrypted books rejected, I/O interruption',flush=True)

def disk(folder):
    # Superfloppy FAT32. Cluster 2 is root, 3 is BOOKS, files from 4.
    data=bytearray(664*512)
    data[:11]=b'\xeb\x58\x90MSWIN4.1'
    def pack(pos,fmt,*args):struct.pack_into('<'+fmt,data,pos,*args)
    pack(11,'HBHBHHBHHHIIIHHIHH',512,1,32,1,0,0,248,0,63,255,0,68632,600,0,0,2,1,6)
    data[66]=41
    data[82:90]=b'FAT32   '
    data[510:512]=b'\x55\xaa'
    pack(32*512,'IIII',0xffffff8,0xfffffff,0xfffffff,0xfffffff)
    pack(32*512+16,'I',0xfffffff)
    offsets=[632*512,633*512,634*512]
    next_cluster=5
    def add(which,sfn,content,name='',attr=32):
        nonlocal next_cluster
        assert len(sfn)==11
        off=offsets[which]
        if name:
            checksum=0
            for c in sfn:
                checksum=(((checksum>>1)|((checksum&1)<<7))+c)&255
            wide=name.encode('utf-16-le')+bytes(2)
            parts=[wide[i:i+26].ljust(26,b'\xff') for i in range(0,len(wide),26)]
            for i in reversed(range(len(parts))):
                rec=parts[i]
                data[off]=i+1+(64 if i==len(parts)-1 else 0)
                data[off+1:off+11]=rec[:10];data[off+11]=15;data[off+13]=checksum
                data[off+14:off+26]=rec[10:22];data[off+28:off+32]=rec[22:]
                off+=32
        first=next_cluster if attr!=16 else 4 if sfn.startswith(b"PHOTOS") else 3
        if content:
            n=(len(content)+511)//512
            for cluster in range(first,first+n):
                pack(32*512+4*cluster,'I',cluster+1 if cluster+1<first+n else 0xfffffff)
            start=(632+first-2)*512
            data[start:start+len(content)]=content
            next_cluster+=n
        data[off:off+11]=sfn;data[off+11]=attr
        pack(off+26,'HI',first,len(content))
        offsets[which]=off+32
    add(0,b'BOOKS      ',b'',attr=16)
    add(0,b'PHOTOS     ',b'',attr=16)
    add(2,b'FIELD~1 PNG',jacket(),'山野的风.png')
    add(2,b'IGNORED JPG',jacket(),attr=2)
    add(2,b'OTHER   TXT',b'Not a photograph')
    add(0,b'ICB00   MD ',b'# hill')
    add(0,b'RIDGE~1 TXT','山风'.encode('gbk'),'山脊上的风.txt')
    add(0,b'NFC     TXT',b'tag')
    add(0,b'HIDDEN  TXT',b'ignored',attr=2)
    add(1,b'WALK~1  EPU',epub(jacket()),'山间漫步·读卡器版本 01.epub')
    add(1,b'WALK~2  AZW',palm('<p>山间清风</p>'.encode(),version=8),'山间漫步·读卡器版本 02.azw3')
    assert next_cluster<34 and offsets[0]<(633*512) and offsets[1]<(634*512)
    with (folder/'books.img').open('wb') as f:
        f.write(data);f.truncate(68632*512)

def storage_test(folder,sdk,cc,objs):
    # Compile a private copy. Match the 32-bit target's LONG and DWORD
    # definitions even when the native toolchain uses 64-bit long.
    fat=folder/'fs'
    fat.mkdir()
    src=sdk/'ap/components/fatfs'
    for file in ['ff.c','ff.h','diskio.h','ffconf.h','ffunicode.c']:
        (fat/file).write_bytes((src/file).read_bytes())
    header=(src/'integer.h').read_bytes()
    header=re.sub(rb'typedef (unsigned )?long\s+((?:DWORD|LONG);)',rb'typedef \1int \2',header)
    (fat/'integer.h').write_bytes(header)
    for name in ['common/bk_include.h','bk_arm_arch.h','os/os.h','time/time.h','bk_uart.h',
                 'FreeRTOS.h','FreeRTOSConfig.h','queue.h','semphr.h']:
        path=fat/name;path.parent.mkdir(exist_ok=True);path.touch()
    (fat/'shim.h').write_text("""#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
typedef void *SemaphoreHandle_t,*HANDLE;
typedef unsigned char uint8;
typedef unsigned short uint16;
typedef unsigned int uint32;
#define BK_LOGD(...)
""",encoding='ascii')
    (fat/'names.c').write_bytes((ap/'reader/fat_names.c.in').read_bytes())
    disk(folder)
    subprocess.run([*cc,'-I'+str(fat),'-include',fat/'shim.h',fat/'names.c',fat/'ffunicode.c',
                    ap/'book_storage.c',here/'test_book_fat.c',*objs,'-o',folder/'fat'],cwd=folder,check=True)
    subprocess.run([folder/'fat'],cwd=folder,check=True,timeout=20)
    subprocess.run([*cc,'-I'+str(fat),'-include',fat/'shim.h',fat/'names.c',fat/'ffunicode.c',
                    ap/'storage.c',ap/'media.c',ap/'terminal.c',ap/'badge_core.c',
                    ap/'control_store.c',here/'test_tf_exfat.c','-ffunction-sections','-Wl,--gc-sections',
                    '-o',folder/'exfat'],cwd=folder,check=True)
    subprocess.run([folder/'exfat'],cwd=folder,check=True,timeout=20)

if __name__=='__main__':
    cli=argparse.ArgumentParser()
    cli.add_argument('--sdk',type=Path,default=os.getenv('SDK_DIR'))
    cli.add_argument('--sanitize',action='store_true')
    args=cli.parse_args()
    if not args.sdk:cli.error('Specify --sdk or set SDK_DIR to the BK7258 SDK root')
    with tempfile.TemporaryDirectory() as tmp:
        folder=Path(tmp)
        cc,objs=compile_reader(folder,args.sdk.resolve(),args.sanitize)
        run(folder)
        check_camera(folder)
        storage_test(folder,args.sdk.resolve(),cc,objs)
