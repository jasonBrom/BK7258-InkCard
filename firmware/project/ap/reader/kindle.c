/* Palm Database, PalmDOC, Mobipocket and KF8. All fields are big-endian.
 * Embedded record numbers are relative to the selected MOBI header. */
#include "internal.h"

enum { MAX_RAW=5*1024*1024, MAX_RECORD=128*1024, MAX_PIECES=16384 };
typedef struct {builder_t *b;unsigned count,base;uint32_t *offset;} palm_t;
typedef struct {
    unsigned compression,raw,records,codepage,version,extra;
    uint32_t fdst,fragments,skeletons,images,cover,thumb,huff,dictionaries;
    bool mobi;
} header_t;

static unsigned record_len(const palm_t *p,unsigned record)
{
    if(record>=p->count-p->base)return 0;
    unsigned i=p->base+record;
    return p->offset[i+1]-p->offset[i];
}
static byte *record_data(palm_t *p,unsigned id,unsigned cap,unsigned *n)
{
    *n=record_len(p,id);
    if(!*n){fail(p->b,DOC_DAMAGED);return NULL;}
    if(*n>cap){fail(p->b,DOC_LIMIT);return NULL;}
    byte *data=allocate(p->b,*n);
    if(!data)return NULL;
    if(!fetch(p->b,p->offset[p->base+id],data,*n)){doc_free(data);return NULL;}
    return data;
}
static bool database(palm_t *p,bool *mobi)
{
    builder_t *b=p->b;
    byte h[78];
    if(!fetch(b,0,h,sizeof h))return false;
    if(!memcmp(h+60,"TPZ0",4) || !memcmp(h,"TPZ0",4))return fail(b,DOC_UNSUPPORTED);
    *mobi=!memcmp(h+60,"BOOKMOBI",8);
    if(!*mobi && memcmp(h+60,"TEXtREAd",8))return fail(b,DOC_UNSUPPORTED);
    p->count=be16(h+76);
    unsigned n=p->count*8;
    if(p->count<2 || !fits(78,n,b->src->size))return fail(b,DOC_DAMAGED);
    byte *table=allocate(b,n);
    if(!table)return false;
    p->offset=(uint32_t *)table;
    if(!fetch(b,78,table,n))return false;
    unsigned previous=n+78;
    for(unsigned i=0;i<p->count;i++){
        unsigned at=be32(table+i*8);
        if(at<previous || at>b->src->size)return fail(b,DOC_DAMAGED);
        p->offset[i]=at;
        previous=at;
    }
    p->offset[p->count]=b->src->size;
    return true;
}
static void field(char *target,unsigned capacity,slice_t raw,unsigned cp)
{
    if(valid_utf8(raw.p,raw.n)){metadata(target,capacity,raw);return;}
    if(raw.n>1024 || (cp!=1252 && cp!=936))return;
    document_t temp={0};
    builder_t sub={.out=&temp};
    if(legacy_text(&sub,raw,false,cp))metadata(target,capacity,(slice_t){temp.text,temp.length});
    doc_release(&temp);
}
static bool header(palm_t *p,header_t *h,const byte *r,unsigned n,uint32_t *next)
{
    builder_t *b=p->b;
    if(n<16)return fail(b,DOC_DAMAGED);
    if(be16(r+12))return fail(b,DOC_LOCKED);
    h->compression=be16(r);
    h->raw=be32(r+4);
    h->records=be16(r+8);
    if(!h->raw || !h->records || h->records>=p->count-p->base)return fail(b,DOC_DAMAGED);
    if(h->raw>MAX_RAW)return fail(b,DOC_LIMIT);
    h->codepage=1252;
    h->fdst=h->skeletons=h->fragments=h->images=h->cover=h->thumb=UINT32_MAX;
    if(!h->mobi)return true;
    if(n<92 || memcmp(r+16,"MOBI",4))return fail(b,DOC_DAMAGED);
    unsigned length=be32(r+20);
    if(length<76 || !fits(16,length,n))return fail(b,DOC_DAMAGED);
    unsigned limit=16+length;
    h->codepage=be32(r+28);
    h->version=be32(r+36);
    if(h->version>8)return fail(b,DOC_UNSUPPORTED);
    if(limit>=112)h->images=be32(r+108);
    if(limit>=120){h->huff=be32(r+112);h->dictionaries=be32(r+116);}
    if(limit>=244 && h->version>=5)h->extra=be16(r+242);
    if(h->version==8){
        if(limit<256)return fail(b,DOC_DAMAGED);
        /* With a single flow, bytes 192..195 can be two legacy
         * content record indices instead of an FDST record number. */
        if(be32(r+196)>1)h->fdst=be32(r+192);
        h->fragments=be32(r+248);
        h->skeletons=be32(r+252);
    }
    document_t *d=b->out;
    if(limit>=132 && (be32(r+128)&64u)){
        if(!fits(limit,12,n) || memcmp(r+limit,"EXTH",4))return fail(b,DOC_DAMAGED);
        unsigned size=be32(r+limit+4),entries=be32(r+limit+8),at=limit+12;
        if(size<12 || !fits(limit,size,n))return fail(b,DOC_DAMAGED);
        for(unsigned i=0;i<entries;i++){
            if(!fits(at,8,limit+size))return fail(b,DOC_DAMAGED);
            unsigned tag=be32(r+at),span=be32(r+at+4);
            if(span<8 || !fits(at,span,limit+size))return fail(b,DOC_DAMAGED);
            slice_t value={r+at+8,span-8};
            if(tag==100)field(d->author,sizeof d->author,value,h->codepage);
            if(tag==503)field(d->title,sizeof d->title,value,h->codepage);
            if(tag==121 && value.n==4)*next=be32(value.p);
            if(tag==201 && value.n==4)h->cover=be32(value.p);
            if(tag==202 && value.n==4)h->thumb=be32(value.p);
            at+=span;
        }
    }
    unsigned title=be32(r+84),len=be32(r+88);
    if(!d->title[0] && fits(title,len,n))field(d->title,sizeof d->title,(slice_t){r+title,len},h->codepage);
    return true;
}
static bool select_header(palm_t *p,header_t *h)
{
    unsigned n;
    uint32_t second=UINT32_MAX;
    byte *r=record_data(p,0,MAX_RECORD,&n);
    if(!r)return false;
    bool ok=header(p,h,r,n,&second);
    doc_free(r);
    if(!ok || h->version>=8 || !second || second==UINT32_MAX)return ok;
    /* EXTH 121 identifies the second header. Some writers point to the
     * preceding BOUNDARY instead. Never append both copies of a dual book. */
    if(second>h->records && second<p->count){
        byte marker[8];
        if(record_len(p,second)==8 && fetch(p->b,p->offset[second],marker,8) &&
           !memcmp(marker,"BOUNDARY",8))second++;
        if(second>=p->count || record_len(p,second)<92)return fail(p->b,DOC_DAMAGED);
        header_t newer={.mobi=true};
        p->base=second;
        r=record_data(p,0,MAX_RECORD,&n);
        if(!r)return false;
        ok=header(p,&newer,r,n,&second);
        doc_free(r);
        if(!ok || newer.version!=8)return fail(p->b,DOC_DAMAGED);
        /* Dual MOBIs keep their shared image records in the old part. */
        if(h->images!=UINT32_MAX && h->images<p->base){
            newer.images=h->images;
            if(h->cover!=UINT32_MAX)newer.cover=h->cover;
            if(h->thumb!=UINT32_MAX)newer.thumb=h->thumb;
        }else if(newer.images<p->count-p->base)newer.images+=p->base;
        else newer.images=UINT32_MAX;
        *h=newer;
    }
    return true;
}
/* Trailers are outside the compressed block. Each optional block ends in
 * a backwards length including the length bytes themselves. */
static bool payload(const byte *s,unsigned *n,unsigned flags)
{
    for(unsigned mask=flags>>1;mask;mask>>=1){
        if(!(mask&1))continue;
        unsigned span=0,bytes=0;
        byte v;
        do{
            if(bytes==*n || bytes==4)return false;
            v=s[*n-1-bytes];
            span|=(unsigned)(v&127u)<<(7*bytes);
            bytes++;
        }while(!(v&128));
        if(span<bytes || span>*n)return false;
        *n-=span;
    }
    if(flags&1u){
        if(!*n)return false;
        unsigned overlap=1u+(s[*n-1]&3u);
        if(overlap>*n)return false;
        *n-=overlap;
    }
    return true;
}
static bool palmdoc(slice_t input,byte *dst,unsigned cap,unsigned *used)
{
    unsigned j=0;
    for(unsigned i=0;i<input.n;){
        unsigned c=input.p[i++];
        if(!c || (c>=9 && c<128)){
            if(j>=cap)return false;
            dst[j++]=(byte)c;
        }else if(c<9){
            if(!fits(i,c,input.n) || !fits(j,c,cap))return false;
            memcpy(dst+j,input.p+i,c);
            i+=c;j+=c;
        }else if(c<192){
            if(i==input.n)return false;
            unsigned pair=((c&63)<<8)|input.p[i++];
            unsigned back=pair>>3,len=(pair&7)+3;
            if(!back || back>j || !fits(j,len,cap))return false;
            while(len--){dst[j]=dst[j-back];j++;}
        }else{
            if(!fits(j,2,cap))return false;
            dst[j++]=' ';dst[j++]=(byte)(c^128);
        }
    }
    *used=j;
    return true;
}

#include "huffman.inc"
#include "kf8.inc"

static bool decode_records(palm_t *p,header_t *h,byte *raw)
{
    builder_t *b=p->b;
    if(h->compression!=1 && h->compression!=2 && h->compression!=17480)return fail(b,DOC_CODEC);
    unsigned cap=1;
    for(unsigned i=1;i<=h->records;i++){
        unsigned n=record_len(p,i);
        if(n>MAX_RECORD)return fail(b,DOC_LIMIT);
        if(n>cap)cap=n;
    }
    byte *record=allocate(b,cap);
    if(!record)return false;
    unsigned total=0;
    huffman_t huff={0};
    bool ok=h->compression!=17480 || read_huff(p,h,&huff);
    for(unsigned i=1;ok && i<=h->records;i++){
        unsigned n=record_len(p,i),written=0,room=h->raw-total;
        if(!fetch(b,p->offset[p->base+i],record,n) || !payload(record,&n,h->extra)){ok=false;break;}
        slice_t data={record,n};
        if(h->compression==2)ok=palmdoc(data,raw+total,room,&written);
        else if(h->compression==17480)ok=decode_huff(&huff,data,raw+total,room,&written);
        else if(n<=room){memcpy(raw+total,record,n);written=n;}
        else ok=false;
        total+=written;
    }
    free_huff(&huff);
    doc_free(record);
    return (ok && total==h->raw) || fail(b,DOC_DAMAGED);
}
static void book_cover(palm_t *p,const header_t *h,unsigned offset)
{
    if(p->b->error || p->b->out->cover || h->images==UINT32_MAX ||
       offset==UINT32_MAX || offset>UINT32_MAX-h->images)return;
    unsigned n,id=h->images+offset;
    if(!record_len(p,id) || record_len(p,id)>1024*1024)return;
    byte *data=record_data(p,id,1024*1024,&n);
    if(data){
        doc_thumbnail(p->b,data,n);
        doc_free(data);
    }
    if(p->b->error!=DOC_IO)p->b->error=DOC_OK;
}
bool read_kindle(builder_t *b)
{
    palm_t p={.b=b};
    header_t h={0};
    bool ok=database(&p,&h.mobi) && select_header(&p,&h);
    byte *raw=ok && !b->preview?allocate(b,h.raw):NULL;
    if(!raw && !b->preview)ok=false;
    if(ok && !b->preview)ok=decode_records(&p,&h,raw);
    if(ok && !b->preview){
        unsigned n=h.raw;
        while(n && !raw[n-1])n--;
        if(h.version==8)ok=kf8(&p,&h,raw,n);
        else if(h.codepage==65001 || (!h.mobi && valid_utf8(raw,n)))
            ok=h.mobi?markup(b,raw,n,DOC_MOBI):plain(b,raw,n);
        else if(h.codepage==1252 || h.codepage==936)ok=legacy_text(b,(slice_t){raw,n},h.mobi,h.codepage);
        else ok=fail(b,DOC_ENCODING);
    }
    if(raw)doc_free(raw);
    if(ok && (!b->window || !b->window->skip_cover)){
        p.base=0;
        book_cover(&p,&h,h.cover);
        if(h.thumb!=h.cover)book_cover(&p,&h,h.thumb);
    }
    if(p.offset)doc_free(p.offset);
    return ok;
}
