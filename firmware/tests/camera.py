"""Synthetic DC-only baseline JPEGs. No host codec or camera files required."""
import struct
import zlib
import subprocess


def four_fields(direction, w=48, h=32, order='<', *, broken=False, progressive=False, stripes=False):
    assert w%16==0 and h%16==0
    def marker(kind, body):
        return bytes([255, kind])+struct.pack('>H',len(body)+2)+body
    sig=b'II' if order=='<' else b'MM'
    exif=b'Exif\0\0'+sig+struct.pack(order+'HIHHHIH2xI',42,0xfffffff0 if broken else 8,1,0x112,3,1,direction,0)
    head=b'\xff\xd8'+marker(0xe1,exif)+marker(0xdb,b'\0'+bytes([8])*64)
    head+=marker(0xc2 if progressive else 0xc0,struct.pack('>BHHB',8,h,w,3)+b'\x01\x11\0\x02\x11\0\x03\x11\0')
    for i in (0,1):
        head+=marker(0xc4,bytes([i,0,0,0,9])+bytes(12)+bytes(range(9)))
        head+=marker(0xc4,bytes([16+i,1])+bytes(16))
    head+=marker(0xda,b'\x03\x01\x00\x02\x11\x03\x11\x00\x3f\x00')
    # Four gray values in clockwise order 32,96,208,152. Single DC,
    # end of block followed by two zero chroma blocks per 8x8 MCU.
    body=[]
    last=0
    codes={}
    for y in range(0,h,8):
        for x in range(0,w,8):
            tone=((-96,-32),(24,80))[2*y>=h][2*x>=w]
            if stripes:tone=96 if (x//8)%2 else -96
            diff=tone-last
            last=tone
            if diff not in codes:
                width=abs(diff).bit_length()
                bits=diff if diff>=0 else (1<<width)-1+diff
                codes[diff]=f'{width:04b}'+(f'{bits:0{width}b}' if width else '')+'0'*11
            body.append(codes[diff])
    data=''.join(body)
    data+='1'*(-len(data)%8)
    encoded=int(data,2).to_bytes(len(data)//8,'big').replace(b'\xff',b'\xff\x00')
    return head+encoded+b'\xff\xd9'


def check_camera(folder):
    path=folder/'photo.jpg'
    def decode(blob, accepted=True, abort=False):
        path.write_bytes(blob)
        info=subprocess.check_output([folder/'reader',path,'photo!' if abort else 'photo'],cwd=folder,timeout=30)
        ok,w,h,reads=map(int,info.split())
        assert bool(ok)==accepted,(ok,w,h,reads)
        if not ok:return
        pixels=(folder/'luma').read_bytes()
        assert len(pixels)==w*h
        values=[pixels[j*w+i] for j in (0,h-1) for i in (0,w-1)]
        return w,h,reads,values,pixels
    orientations=['0123','1032','3210','2301','0213','2031','3120','1302']
    for order in ['<','>']:
        for i,key in enumerate(orientations,1):
            w,h,reads,values,pixels=decode(four_fields(i,order=order))
            assert (w,h)==((48,32) if i<5 else (32,48))
            assert all(abs(v-[32,96,152,208][int(k)])<=2 for v,k in zip(values,key)),(i,key,values)
            assert all(abs(pixels[y*w+x]-values[(y>=h//2)*2+(x>=w//2)])<=1
                       for y in range(h) for x in range(w))
    for jpeg in [four_fields(7,broken=True),four_fields(9),four_fields(0)]:
        assert decode(jpeg)[:2]==(48,32)
    decode(four_fields(1,progressive=True),False)
    # Each output pixel covers two opposite input pixels on both axes.
    # Picking a single input pixel makes this periodic image solid black.
    def chunk(name,data):
        return struct.pack('>I',len(data))+name+data+struct.pack('>I',zlib.crc32(name+data))
    head=struct.pack('>IIBBBBB',1920,128,8,0,0,0,0)
    grid=(b'\0'+b'\0\xff'*960+b'\0'+b'\xff\0'*960)*64
    check=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',head)+chunk(b'IDAT',zlib.compress(grid))+chunk(b'IEND',b'')
    w,h,_,_,pixels=decode(check)
    assert (w,h)==(960,64) and set(pixels)=={128}
    # A stripe boundary falls a third of the way through a camera pixel.
    # For orientation 6 the same transition runs across rows.
    for rotate in (1,6):
        w,h,_,_,pixels=decode(four_fields(rotate,2880 if rotate==1 else 4800,240,stripes=True))
        axis=range(1,18) if rotate==1 else (j*w for j in range(1,18))
        for x,index in enumerate(axis,1):
            expected=sum(224 if (j//8)%2 else 32 for j in range(x*3,x*3+3))/3
            assert abs(pixels[index]-expected)<=2,(rotate,w,h,x,pixels[index],expected)
    mobile=four_fields(6,4096,3072)
    w,h,reads,values,_=decode(mobile)
    assert (w,h)==(960,1280) and reads>=4 and values[0]>values[1]
    decode(mobile,False,True)
    decode(mobile[:len(mobile)//2],False)
    print('PASS integer PNG/JPEG reduction, 8 Exif orientations × 2 byte orders, 12 MP streamed JPEG, header fallback, interrupted TF and truncated frame',flush=True)
