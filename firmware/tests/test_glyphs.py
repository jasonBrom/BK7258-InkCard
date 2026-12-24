"""Decode every bitmap using the device decoder and check the original font."""
import tempfile,hashlib,subprocess
from pathlib import Path
ap=Path(__file__).resolve().parents[1]/"project/ap"
import sys
subprocess.run([sys.executable,'-B',ap.parents[1]/'tools/typography.py'],check=True)
code=r'''
#include <stdint.h>
#include <stdio.h>
#include "ink_assets.inc"
#include "ink_unpack.h"
#include "mi_labels.inc"
#include "mi_reading.inc"
#include "mi_titles.inc"
int main(void){
    unsigned char frame[48002]={0};
    {
        const uint8_t *pic=pic_uplink;
        unsigned len=sizeof pic_uplink;
        memset(frame,0x69,sizeof frame);
        if(ink_unpack_strip(frame+1,60,800,pic,259) || !ink_unpack_strip(frame+1,60,800,pic,len) ||
           frame[0]!=0x69 || frame[48001]!=0x69)return 29;
        for(unsigned j=0;j<800;j++){
            if(fwrite(frame+1+j*60,1,60,stdout)!=60)return 30;
            for(unsigned i=60;i<60;i++)if(frame[1+60*j+i]!=0x69)return 31;
        }
    }
    {
        const uint8_t *pic=pic_orbital;
        unsigned len=sizeof pic_orbital;
        memset(frame,0x69,sizeof frame);
        if(ink_unpack_strip(frame+1,60,800,pic,259) || !ink_unpack_strip(frame+1,60,800,pic,len) ||
           frame[0]!=0x69 || frame[48001]!=0x69)return 29;
        for(unsigned j=0;j<800;j++){
            if(fwrite(frame+1+j*60,1,60,stdout)!=60)return 30;
            for(unsigned i=60;i<60;i++)if(frame[1+60*j+i]!=0x69)return 31;
        }
    }
    {
        const uint8_t *pic=pic_uplink_small;
        unsigned len=sizeof pic_uplink_small;
        memset(frame,0x69,sizeof frame);
        if(ink_unpack_strip(frame+1,39,520,pic,259) || !ink_unpack_strip(frame+1,39,520,pic,len) ||
           frame[0]!=0x69 || frame[48001]!=0x69)return 29;
        for(unsigned j=0;j<520;j++){
            if(fwrite(frame+1+j*60,1,39,stdout)!=39)return 30;
            for(unsigned i=39;i<60;i++)if(frame[1+60*j+i]!=0x69)return 31;
        }
    }
    {
        const uint8_t *pic=pic_orbital_small;
        unsigned len=sizeof pic_orbital_small;
        memset(frame,0x69,sizeof frame);
        if(ink_unpack_strip(frame+1,39,520,pic,259) || !ink_unpack_strip(frame+1,39,520,pic,len) ||
           frame[0]!=0x69 || frame[48001]!=0x69)return 29;
        for(unsigned j=0;j<520;j++){
            if(fwrite(frame+1+j*60,1,39,stdout)!=39)return 30;
            for(unsigned i=39;i<60;i++)if(frame[1+60*j+i]!=0x69)return 31;
        }
    }
    if(sizeof pic_pass!=7776 || fwrite(pic_pass,1,7776,stdout)!=7776)return 32;
    unsigned char b[72];
    unsigned total=0,references=0;
    for(unsigned i=0;i<INK_GLYPH_COUNT;i++){
        unsigned tag=ink_glyph_tag(i);
        if(ink_stream(i)!=glyph_bytes+total)return 21;
        total+=tag&63u;
        if(total>sizeof glyph_bytes)return 22;
        if(tag&64u){
            const unsigned char *ptr=ink_stream(i);
            if((tag&63u)<2)return 23;
            unsigned d=INK_FIRST_CJK+((((ptr[0]|ptr[1]<<8)&4095u)*(INK_GLYPH_COUNT-INK_FIRST_CJK))>>12);
            if(d>=INK_GLYPH_COUNT || (ink_glyph_tag(d)&64u))return 24;
            references++;
        }
        ink_unpack_glyph(b,i);
        if(fwrite(b,1,sizeof b,stdout)!=sizeof b)return 1;
    }
    if(total!=sizeof glyph_bytes || !references)return 25;
    fprintf(stderr,"PASS %u direct, %u predicted once, %u bytes incl. indices and context tables\n",
       INK_GLYPH_COUNT-references,references,(unsigned)(sizeof glyph_bytes+sizeof glyph_context+
       sizeof glyph_size+sizeof glyph_index+sizeof ink_equal+sizeof ink_prob+sizeof zone24));
    uint8_t tmp[182];
    unsigned n=sizeof(label_chars)/sizeof(label_chars[0]);
    const unsigned sizes[]={20,22,24,28,32};
    const uint8_t *bases[]={label20,label22,label24,label28,label32};
    const uint16_t *positions[]={offset20,offset22,offset24,offset28,offset32};
    const uint8_t *zones[]={zone20,zone22,zone24,zone28,zone32};
    const unsigned lens[]={sizeof label20,sizeof label22,sizeof label24,sizeof label28,sizeof label32};
    for(unsigned j=0;j<5;j++){
        unsigned w=sizes[j],used=(w+7)/8*w;
        const uint8_t *base=bases[j],*zone=zones[j];
        const uint16_t *pos=positions[j];
        if(pos[0] || pos[n]!=lens[j])return 2;
        for(unsigned i=0;i<n;i++){
            if(pos[i]>pos[i+1] || (i && label_chars[i]<=label_chars[i-1]))return 3;
            memset(tmp,0x55,sizeof tmp);
            ink_decode(tmp+1,w,zone,base+pos[i],base+pos[i+1]);
            if(tmp[0]!=0x55||tmp[used+1]!=0x55||fwrite(tmp+1,1,used,stdout)!=used)return 4;
        }
    }
    n=sizeof prose_chars/sizeof prose_chars[0];
    if(prose_index[0] || prose_index[n]!=sizeof prose32)return 40;
    for(unsigned i=0;i<n;i++){
        if(prose_index[i]>=prose_index[i+1] || (i && prose_chars[i]<=prose_chars[i-1]))return 41;
        memset(tmp,0x55,sizeof tmp);
        ink_decode(tmp+1,32,zone32,prose32+prose_index[i],prose32+prose_index[i+1]);
        if(tmp[0]!=0x55||tmp[129]!=0x55||fwrite(tmp+1,1,128,stdout)!=128)return 42;
    }
    if(prose36_index[0] || prose36_index[n]!=sizeof prose36)return 51;
    for(unsigned i=0;i<n;i++){
        if(prose36_index[i]>=prose36_index[i+1])return 52;
        memset(tmp,0x91,sizeof tmp);
        ink_decode36(tmp+1,zone36,prose36+prose36_index[i],prose36+prose36_index[i+1]);
        if(tmp[0]!=0x91 || tmp[181]!=0x91 || fwrite(tmp+1,1,180,stdout)!=180)return 53;
    }
    n=sizeof title_keys/sizeof title_keys[0];
    if(title_offset[0] || title_offset[n]!=sizeof title_bits)return 43;
    for(unsigned i=0;i<n;i++){
        unsigned h=title_keys[i]>>16, w=(title_keys[i]&65535u)<128?h/2:h;
        if((unsigned)(title_offset[i+1]-title_offset[i])!=h*((w+7)/8) ||
           (i && title_keys[i]<=title_keys[i-1]))return 44;
    }
    if(fwrite(title_bits,1,sizeof title_bits,stdout)!=sizeof title_bits)return 45;
    const ink_latin_t *const faces[]={&latin16,&latin20,&latin22,&latin24,&latin26,&latin28,&latin30,&latin32,&latin34,&latin36,&latin40,&latin44};
    const unsigned dims[]={16,20,22,24,26,28,30,32,34,36,40,44};
    for(unsigned j=0;j<sizeof dims/sizeof *dims;j++){
        unsigned h=dims[j],pitch=(h+15)/16;
        for(unsigned i=0;i<(h>=40?15:95);i++){
            memset(tmp,0x67,sizeof tmp);
            ink_unpack_latin(tmp+1,faces[j],i,h);
            if(tmp[0]!=0x67||tmp[h*pitch+1]!=0x67||fwrite(tmp+1,pitch,h,stdout)!=h)return 5;
        }
    }
    if(figure_pos[0]!=0 || figure_pos[12]!=sizeof figure_runs)return 6;
    for(unsigned i=0;i<12;i++){
        const uint8_t *p=figure_runs+figure_pos[i],*end=figure_runs+figure_pos[i+1];
        unsigned top=0;
        while(p<end){
            unsigned tag=*p++,n=(tag>>2)+1;
            memset(tmp,0,9);
            if(end-p<2*(tag&3))return 7;
            for(unsigned j=0;j<(tag&3);j++){
                unsigned a=*p++,b=*p++;
                if(a>=b||b>72)return 8;
                for(unsigned x=a;x<b;x++)tmp[x/8]|=128u>>(x&7);
            }
            for(unsigned j=0;j<n;j++)if(fwrite(tmp,1,9,stdout)!=9)return 9;
            top+=n;
        }
        if(top!=112)return 10;
    }
    for(unsigned sh=72;sh<=112;sh+=40)
        for(unsigned size=1;size<=196;size++)
            for(unsigned edge=0;edge<=sh;edge++){
                unsigned pos=ink_ceil(edge,size,sh);
                if(pos>size || (pos && (pos-1)*sh/size>=edge) || pos*sh/size<edge)return 11;
            }
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)
    (p/"unpack.c").write_text(code)
    subprocess.run(["gcc","-O2","-fsanitize=address,undefined","-no-pie","-I",str(ap),str(p/"unpack.c"),"-o",str(p/"unpack")],check=True)
    raw=subprocess.check_output([str(p/"unpack")])
    for name,n,digest in [
        ('uplink', 48000, 'f408480bb256741879747a9f3afdb2d8feb3930354299c9b0643eca89692be5d'),
        ('orbital', 48000, '0e5dbb0320b27f43a9c825f27821e2185f2108e9e100689ccb4583ad294d38a1'),
        ('uplink_small', 20280, 'b366b16521260aeb53fda8381ae86d07fa205a2c3a6551a0eee64c95de7ff554'),
        ('orbital_small', 20280, '333e382bc2c469ce267e4d95c62d56ac1a805fc74b1cf0679fad5afd3a7cb4ff')]:
        assert hashlib.sha256(raw[:n]).hexdigest()==digest
        raw=raw[n:]
        print("PASS",name,n,"bytes bounded direct-to-framebuffer decode, exact match")
    assert hashlib.sha256(raw[:7776]).hexdigest()=='fac8d2c7d29f55b1ea726496db7d02d729ca2882dbd4dbaa169c1366fd0f1252'
    raw=raw[7776:]
    print("PASS 432x144 motion skyline exact match")
    import json
    meta=json.loads((ap.parents[1]/"tools/misans.json").read_text(encoding="utf8"))
    raw,labels=raw[:meta['bytes']],raw[meta['bytes']:]
    aux=json.loads((ap.parents[1]/"tools/misans-native.json").read_text(encoding="utf8"))
    for w in (20,22,24,28,32):
        ref=aux[str(w)]
        step=(w+7)//8
        n=ref['glyphs']*w*step
        part,labels=labels[:n],labels[n:]
        assert len(part)==n and hashlib.sha256(part).hexdigest()==ref['sha256']
        for i in range(0,n,w*step):
            tile=part[i:i+w*step]
            assert not any(tile[:step]) and not any(tile[-step:])
            assert all((tile[j]&128)==0 and not tile[j+step-1]&((1<<(step*8-w+1))-1) for j in range(0,len(tile),step))
        print("PASS native MiSans",w,"px",ref['glyphs'],"UI glyphs,",n,"bytes bit-exact and 1px clear")
    for name in ('reader32','reader36','headings'):
        ref=aux[name]
        n=ref.get('size',(180 if name=='reader36' else 128)*ref['glyphs'])
        part,labels=labels[:n],labels[n:]
        assert len(part)==n and hashlib.sha256(part).hexdigest()==ref['sha256']
        if name=='reader36':
            assert all(not any(part[k:k+5]+part[k+175:k+180]) and any(part[k:k+180]) for k in range(0,n,180))
            assert all(not(part[k]&128 or part[k+4]&31) for k in range(0,n,5))
        if name=='reader32':
            assert all(not any(part[k:k+4]+part[k+124:k+128]) and any(part[k:k+128]) for k in range(0,n,128))
            assert all(not(part[k]&128 or part[k+3]&1) for k in range(0,n,4))
        print('PASS MiSans',name,ref['glyphs'],'native cells',n,'bytes bit-exact')
    for h in (16,20,22,24,26,28,30,32,34,36,40,44):
        ref=aux['latin'][str(h)]
        n=ref['size']
        assert n==(15 if h>=40 else 95)*h*((h+15)//16)
        part,labels=labels[:n],labels[n:]
        assert len(part)==n and hashlib.sha256(part).hexdigest()==ref['sha256']
    assert len(labels)==12*72*112//8 and hashlib.sha256(labels).hexdigest()==meta['digits_sha256']
    print("PASS 980 Latin cells, 12 MiSans figures, 1..196 scaled edges match old nearest pixel mapping")
    assert len(raw)==meta["count"]*72==meta["bytes"] and hashlib.sha256(raw).hexdigest()==meta["bitmap_sha256"]
    assert all(not (x[0] or x[-1] or x[1] or x[-2] or x[2] or x[-3]) and
               all(not (x[j]&128 or x[j+2]&1) for j in range(0,72,3)) for x in (raw[i:i+72] for i in range(0,len(raw),72)))
    print("PASS MiSans firmware decoder",meta['count'],"glyphs,",len(raw),"bytes bit-exact, 1px clear in every cell")
