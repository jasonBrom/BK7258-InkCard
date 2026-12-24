"""Random access to 24x24 MiSans glyphs. At most one independent reference per glyph.
Pack the full-width art with a causal monochrome stream for direct decode to FB."""
from pathlib import Path
import hashlib,math,sys,re,struct,subprocess
def data(name,x):
    return "static const unsigned char "+name+"[] = {\n"+'\n'.join(','.join(map(str,x[i:i+48]))+',' for i in range(0,len(x),48))+"\n};\n"
def by(s):return bytes(int(v) for v in s.split(',') if v.strip())
def photo_bits(src,w,h):
    # Three bits to the left and five centred above. Each row is
    # zero-padded beyond the two edges. No extra row buffer on device.
    assert not w%8 and len(src)==w//8*h
    up=0
    for i in range(0,len(src),w//8):
        row=int.from_bytes(src[i:i+w//8],'big')<<2
        for x in range(w+1,1,-1):
            yield ((row>>(x+1))&7)|(((up>>(x-2))&31)<<3), (row>>x)&1
        up=row

PLATES={'uplink':('uplink',480,800),'orbital':('orbital',480,800),
        'uplink_small':('uplink',312,520),'orbital_small':('orbital',312,520),
        'shelter':('shelter',264,396),'pass':('pass',432,144)}
def plates(folder):
    # Target native panel pixels. No run-time rescaling of built-in images.
    from PIL import Image,ImageOps
    for name,(file,w,h) in PLATES.items():
        with Image.open(folder/'art'/(file+'.png')) as source:
            page=ImageOps.pad(source.convert('L'),(w,h),Image.Resampling.LANCZOS,color=255)
            buf=page.point(lambda v:255 if v>=157 else 0,mode='1').tobytes()
            yield name,buf
def picture(m):
    name=m[1]
    if name=='pic_pass' or name[4:] not in PLATES:return m[0]
    w,h=PLATES[name[4:]][1:]
    return compress_plate(name,by(m[2]),w,h)

def compress_plate(name,src,w,h):
    freq=[[0,0] for _ in range(256)]
    for ctx,bit in photo_bits(src,w,h):freq[ctx][bit]+=1
    codes=bytes(round(510*math.asin(math.sqrt(a/(a+b)))/math.pi) if a+b else 128
                for a,b in freq)
    prob=[TABLE[k] for k in codes]
    out=codes+range_encode((prob[ctx],bit) for ctx,bit in photo_bits(src,w,h))
    print(name,len(src),'->',len(out),'sha',hashlib.sha256(src).hexdigest())
    return data(name,out)

def direct_budget(index,first):
    # Two bytes buy a direct stream for most close ties. For the common
    # first-level Chinese repertoire, allow up to six to avoid two decodes.
    if 0<=index-first<0x9ff0-0x4e00:
        try:
            if 0xb0<=chr(0x4e00+index-first).encode('gb2312')[0]<=0xd7:return 6
        except UnicodeEncodeError:pass
    return 2

# 12 bits of causal context and eight spatial classes, shared across
# the full 24px face and the compact and title faces. This class map
# groups cells with similar conditional ink frequencies. It is a fixed
# codec parameter. Changing it requires regenerating all streams.
SPATIAL=tuple(int(c) for c in (
    "1115233355363333355111"
    "1722226662222226666511"
    "1222422222222222277651"
    "1620222000022222777651"
    "1633222000007777777651"
    "1500222000007777777351"
    "1523220000007777777351"
    "1620220000007777777351"
    "1500200000007777777351"
    "1540200000007777777351"
    "1520207000007777777351"
    "1530220000007777777351"
    "1644223000007777777351"
    "1544220000007777773351"
    "1544220000007777773351"
    "1544270000007777773351"
    "1544433000007777773351"
    "1504433700077777773351"
    "1634446444444444444451"
    "1645556666666666644451"
    "1111111111111111111151"
    "1111111111111111111111"
))
assert len(SPATIAL)==22*22
def zones(w):
    inner=w-2
    coords=[((2*i+1)*22)//(2*inner) for i in range(inner)]
    return bytes(SPATIAL[22*y+x] for y in coords for x in coords)

def symbols(x,w=24):
    a=b=c=0
    step=(w+7)//8
    shift=8*step-w+1
    assert not any(x[:step]) and not any(x[-step:])
    z=(ZONES[w])
    j=0
    for y in range(1,w-1):
        full=int.from_bytes(x[step*y:step*y+step],'big')
        bits=full>>shift
        assert (bits<<shift)==full and bits<(1<<(w-2))
        row=0
        for i in range(w-3,-1,-1):
            ctx=((row&7)|((((a<<2)>>i)&31)<<3)|
                 ((((b<<1)>>i)&7)<<8)|(((c>>i)&1)<<11)|(z[j]<<12))
            bit=(bits>>i)&1
            yield ctx,bit
            row=(row<<1)|bit
            j+=1
        c,b,a=b,a,bits

ZONES={w:zones(w) for w in (20,22,24,28,32,36)}
SCALE=1<<14
TABLE=[max(1,min(SCALE-1,round(SCALE*math.sin(k*math.pi/510)**2))) for k in range(256)]
def encode(tile,w,probs):
    return range_encode((probs[ctx],bit) for ctx,bit in symbols(tile,w))

def range_encode(stream):
    lo,width,digits=0,0xffffffff,4
    for prob,bit in stream:
        split=(width>>14)*prob
        if bit:lo+=split;width-=split
        else:width=split
        while width<1<<24:
            lo<<=8
            width<<=8
            digits+=1
    # Independent streams. The implicit tail is all zeroes.
    end=lo+width-1
    tail=3
    while tail<digits and (end>>(8*(tail+1)))<<(8*(tail+1))>=lo:
        tail+=1
    n=digits-tail
    return (end>>(8*tail)).to_bytes(n,'big')

def native_stream(bits,w,probs):
    stride=((w+7)//8)*w
    out=bytearray()
    index=[0]
    for i in range(0,len(bits),stride):
        out.extend(encode(bits[i:i+stride],w,probs))
        index.append(len(out))
    assert index[-1]<65536
    print('native',w,len(bits),'->',len(out)+2*len(index)+len(ZONES[w]))
    return (('' if w==24 else data('zone'+str(w),ZONES[w]))+data('label'+str(w),out)+
         'static const unsigned short offset'+str(w)+'[]={'+','.join(map(str,index))+'};\n')

def offsets(name,starts):
    assert starts[-1]<65536
    return 'static const unsigned short '+name+'[]={'+','.join(map(str,starts))+'};\n'

def digit_stream(bits):
    """Large figures consist of a small number of flat horizontal spans.
    Split equal scanlines only at a glyph boundary or a 64-row limit."""
    from itertools import groupby
    stream=bytearray()
    idx=[0]
    assert len(bits)==12*112*9
    for k in range(12):
        top=k*1008
        rows=(bits[j:j+9] for j in range(top,top+1008,9))
        for row,run in groupby(rows):
            bounds=[span.span() for span in re.finditer('1+',format(int.from_bytes(row,'big'),'072b'))]
            assert len(bounds)<=3
            n=sum(1 for _ in run)
            while n:
                h=min(n,64)
                stream.append((h-1)*4+len(bounds))
                for l,r in bounds:stream.extend((l,r))
                n-=h
        idx.append(len(stream))
    print('Figures 72x112',len(bits),'->',2*len(idx)+len(stream))
    return offsets("figure_pos",idx)+data("figure_runs",stream)

def latin_stream(height,bits):
    """Independent row dictionaries. A short token emits 1 or 2 copies of
    one of the 96 most common rows. Two bytes cover every other case."""
    from collections import Counter
    from itertools import groupby
    width=(height+15)//16
    name='latin'+str(height)
    stride=width*height
    assert len(bits)%stride==0
    rows=[bytes(bits[i:i+width]) for i in range(0,len(bits),width)]
    counts=Counter(rows)
    dictionary=sorted(counts,key=lambda x:(-counts[x],x))
    assert len(dictionary)<=512
    ids={row:i for i,row in enumerate(dictionary)}
    stream=bytearray()
    idx=[0]
    for j in range(0,len(rows),height):
        for row,run in groupby(rows[j:j+height]):
            k=ids[row]
            n=sum(1 for _ in run)
            while n:
                h=min(32,n)
                if h<=2 and k<96:stream.append(k+96*(h-1))
                else:stream.extend([192+(h-1)*2+(k>>8),k&255])
                n-=h
        idx.append(len(stream))
    print(name,len(bits),'->',len(dictionary)*width+2*len(idx)+len(stream))
    return (data(name+'_rows',b''.join(dictionary))+data(name+'_runs',stream)+
            offsets(name+'_index',idx)+'static const ink_latin_t '+name+
            '={'+name+'_rows,'+name+'_runs,'+name+'_index};\n')

def load_probs(assets):
    k=re.search(r'glyph_context\[\] = \{([^}]+)\};',assets.read_text(encoding='ascii'))
    codes=by(k[1])
    assert len(codes)==8*4096
    return [TABLE[v] for v in codes]

PREDICTOR=Path(__file__).with_name('glyph-prediction.bin')

def prediction_table(raw,codes,first,fit_path):
    # The bundled map holds reference IDs and a CDF. It contains no pixel data.
    # Refit with the supplied C++ program after a font or rasterizer change.
    count=len(raw)//72
    digest=hashlib.sha256(ZONES[24]+codes+raw).digest()
    if fit_path:
        trained=subprocess.run([str(Path(fit_path).resolve()),str(count),str(first)],
                input=ZONES[24]+codes+raw,stdout=subprocess.PIPE,check=True).stdout
        blob=b'GPR1'+digest+trained
    else:
        blob=PREDICTOR.read_bytes()
    if blob[:36]!=b'GPR1'+digest:
        raise ValueError('MiSans raster differs from the trained reference map. Use --refit PATH-TO-GLYPH-FIT')
    if struct.unpack_from('<HH',blob,36)!=(count,first):raise ValueError('Reference map version mismatch')
    cdf=struct.unpack_from('<1024H',blob,40)
    assert 0<min(cdf) and max(cdf)<SCALE
    pos=2088
    refs=[]
    for i in range(count):
        present=blob[pos]
        pos+=1
        if present not in (0,1):raise ValueError('Corrupt glyph map')
        refs.append(struct.unpack_from('<H',blob,pos)[0] if present else None)
        pos+=2*present
    assert len(blob)==pos
    assert all(refs[first+((k*(count-first))>>12)] is None for k in range(4096))
    if fit_path:PREDICTOR.write_bytes(blob)
    return cdf,refs

def predicted(x,base,tag,codes,probs,cdf):
    side=tag>>14
    width=(7,10,14,18)[(tag>>12)&3]
    x0,x1=(22-width if side==1 else 0),(width if side==0 else 22)
    y0,y1=(22-width if side==3 else 0),(width if side==2 else 22)
    prior=prev=d=0
    src=symbols(x)
    for y in range(22):
        word=int.from_bytes(base[3*y+3:3*y+6],'big')>>1
        errors=0
        for col in range(22):
            k,b=next(src)
            if not (x0<=col<x1 and y0<=y<y1):
                yield probs[k],b
                continue
            i=21-col
            expected=(word>>i)&1
            e=b^expected
            cp=(255-codes[k] if expected else codes[k])>>2
            up=(prev<<1>>i)&7
            context=min(15,(5 if errors&1 else 0)+(2 if errors&6 else 0)+
                         (3 if up&2 else 0)+(2 if up&5 else 0)+(prior>>i&1)+min(6,d>>5))
            equal=cdf[context*64+cp]
            yield (SCALE-equal if expected else equal),b
            d=d-(d>>5)+e*32
            errors=errors*2+e
        prior,prev=prev,errors<<(22-x1)

def compress(raw,first,fit_path):
    assert raw and not len(raw)%72
    freq=[[0,0] for _ in range(8*4096)]
    for i in range(0,len(raw),72):
        for ctx,bit in symbols(raw[i:i+72]):
            freq[ctx][bit]+=1
    table=TABLE
    codes=bytes(round(510*math.asin(math.sqrt(a/(a+b)))/math.pi) if a+b else 128
                for a,b in freq)
    probs=[table[k] for k in codes]
    cdf,refs=prediction_table(raw,codes,first,fit_path)
    out=bytearray()
    idx=bytearray()
    sizes=[]
    for i in range(0,len(raw),72):
        if len(sizes)%32==0:idx.extend(len(out).to_bytes(3,'little'))
        tag=refs[i//72]
        if tag is None:
            encoded=encode(raw[i:i+72],24,probs)
        else:
            anchor=first+(((tag&4095)*(len(refs)-first))>>12)
            anchor_bytes=raw[72*anchor:72*anchor+72]
            encoded=struct.pack('<H',tag)+range_encode(predicted(raw[i:i+72],anchor_bytes,tag,codes,probs,cdf))
            direct=encode(raw[i:i+72],24,probs)
            if len(direct)<=len(encoded)+direct_budget(i//72,first):
                encoded=direct
                tag=None
        assert len(encoded)<64
        sizes.append(len(encoded)+(64 if tag is not None else 0))
        out.extend(encoded)
    packed=bytearray((len(sizes)*7+7)//8+1)
    for i,n in enumerate(sizes):
        v=n<<((7*i)%8)
        j=7*i//8
        packed[j]|=v&255
        packed[j+1]|=v>>8
    cost=2*len(cdf)+len(idx)+len(packed)+len(out)+len(codes)+len(table)*2+len(ZONES[24])
    print('font',len(sizes),'bytes',len(raw),'->',cost,'longest',max(s&63 for s in sizes),'references',sum(s>=64 for s in sizes),'sha',hashlib.sha256(raw).hexdigest())
    z='static const unsigned short ink_prob[256]={\n'+'\n'.join(','.join(map(str,table[i:i+16]))+',' for i in range(0,256,16))+'\n};\n'
    z+='static const unsigned short ink_equal[1024]={\n'+'\n'.join(','.join(map(str,cdf[i:i+16]))+',' for i in range(0,1024,16))+'\n};\n'
    z+=f'#define INK_FIRST_CJK {first}u\n'
    return (data('zone24',ZONES[24])+z+f'#define INK_GLYPH_COUNT {len(sizes)}u\n'+data('glyph_context',codes)+
            data('glyph_index',idx)+data('glyph_size',packed)+data('glyph_bytes',out))

def pack(src,dst,fit_path=None):
    s=Path(src).read_text(encoding='utf8')
    head,body=s.split('static const unsigned char glyphs[] = {')
    raw=by(body.split('};')[0])
    head=re.sub(r'static const unsigned char (pic_\w+)\[\] = \{([^}]+)\};',picture,head)
    extra=re.search(r'extra_chars\[\] = \{([^}]+)\};',head)
    first=95+len(extra[1].split(','))
    Path(dst).write_bytes((head+compress(raw,first,fit_path)).encode())
if __name__=='__main__':pack(*sys.argv[1:3])
