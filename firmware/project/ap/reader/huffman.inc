/* HUFF/CDIC phrases can be made of other phrases. Each expansion has
 * an explicit frame, a nesting bound and a shared operation budget. */
enum { CDIC_RECORDS=64, HUFF_DEPTH=16 };
typedef struct {
    byte *table,*dict[CDIC_RECORDS];
    unsigned count,bits,steps;
    const byte *fast,*range;
} huffman_t;
static void free_huff(huffman_t *h)
{
    if(h->table)doc_free(h->table);
    for(unsigned i=0;i<CDIC_RECORDS;i++)if(h->dict[i])doc_free(h->dict[i]);
}
static bool read_huff(palm_t *p,header_t *header,huffman_t *h)
{
    builder_t *b=p->b;
    unsigned total=header->dictionaries,id=header->huff,n;
    if(total<2 || total>CDIC_RECORDS+1 || !fits(id,total,p->count-p->base))
        return fail(b,DOC_DAMAGED);
    const byte *t=h->table=record_data(p,id,MAX_RECORD,&n);
    if(!t)return false;
    if(n<24 || memcmp(t,"HUFF",4) || be32(t+4)!=24 ||
       !fits(be32(t+8),1024,n) || !fits(be32(t+12),256,n))return fail(b,DOC_DAMAGED);
    h->fast=t+be32(t+8);
    h->range=t+be32(t+12);
    unsigned loaded=0,budget=2*1024*1024;
    for(unsigned j=0;j<total-1;j++){
        t=h->dict[j]=record_data(p,id+j+1,MAX_RECORD,&n);
        if(!t)return false;
        if(n>budget)return fail(b,DOC_LIMIT);
        budget-=n;
        if(n<16 || memcmp(t,"CDIC",4) || be32(t+4)!=16)return fail(b,DOC_DAMAGED);
        unsigned entries=be32(t+8),bits=be32(t+12);
        if(!j){h->count=entries;h->bits=bits;}
        if(bits>16 || bits!=h->bits || entries!=h->count || loaded>=entries)
            return fail(b,DOC_DAMAGED);
        unsigned m=entries-loaded;
        if(m>1u<<bits)m=1u<<bits;
        if(!fits(16,m*2,n))return fail(b,DOC_DAMAGED);
        for(unsigned i=0;i<m;i++){
            unsigned pos=16+be16(t+16+2*i);
            if(pos<16+2*m || !fits(pos,2,n) || !fits(pos+2,be16(t+pos)&32767u,n))
                return fail(b,DOC_DAMAGED);
        }
        loaded+=m;
    }
    h->steps=header->raw*6u+4096;
    return loaded==h->count || fail(b,DOC_DAMAGED);
}
typedef struct {slice_t data;unsigned index;} bit_input_t;
static bool decode_huff(huffman_t *h,slice_t src,byte *dst,unsigned cap,unsigned *length)
{
    bit_input_t input[HUFF_DEPTH]={{src,0}};
    unsigned depth=1,out=0;
    while(depth){
        bit_input_t *s=&input[depth-1];
        unsigned at=s->index>>3,shift=s->index&7,left=8*s->data.n-s->index;
        if(!left){depth--;continue;}
        if(!h->steps)return false;
        h->steps--;
        uint32_t code=0;
        for(unsigned j=0;j<4;j++)
            code=(code<<8)|(at+j<s->data.n?s->data.p[at+j]:0);
        code<<=shift;
        if(shift && at+4<s->data.n)code|=s->data.p[at+4]>>(8-shift);
        unsigned rule=be32(h->fast+4*(code>>24));
        unsigned bits=rule&31,max=rule>>8;
        if(!bits)return false;
        if(!(rule&128)){
            while(bits<=32 && (code>>(32-bits))<be32(h->range+8*(bits-1)))bits++;
            if(bits>32)return false;
            max=be32(h->range+8*(bits-1)+4);
        }
        if(bits>left){depth--;continue;} /* Last byte is bit-padded. */
        s->index+=bits;
        unsigned key=code>>(32-bits);
        if(key>max || max-key>=h->count)return false;
        unsigned idx=max-key,part=idx>>h->bits;
        if(part>=CDIC_RECORDS || !h->dict[part])return false;
        const byte *block=h->dict[part]+16;
        unsigned local_id=idx&((1u<<h->bits)-1);
        const byte *rec=block+be16(block+local_id*2);
        unsigned tag=be16(rec),n=tag&32767u;
        if(tag&32768u){
            if(!fits(out,n,cap))return false;
            memcpy(dst+out,rec+2,n);out+=n;
        }else{
            if(depth==HUFF_DEPTH)return false;
            input[depth++]=(bit_input_t){{rec+2,n},0};
        }
    }
    *length=out;
    return true;
}
