#pragma once
#include <stdint.h>
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif
#include <stdbool.h>
#include <string.h>
/* Sparse offsets index blocks of 32 cells. The six low bits encode
 * length. Bit 6 selects a single, independently coded reference. */
static inline unsigned ink_glyph_tag(unsigned id)
{
    unsigned offset=7u*id;
    const uint8_t *p=glyph_size+(offset>>3);
    return ((p[0]|(p[1]<<8))>>(offset&7u))&127u;
}
/* All faces have a guaranteed 1-pixel clear border. Decode only the
 * interior. Row histories are 18, 22 or 30 bits wide, so the two-bit
 * horizontal lookahead fits in a uint32_t even for the 32-pixel face. */
static inline void ink_decode_upper(uint8_t *bits,unsigned w,const uint8_t *zone,
                              const uint8_t *p,const uint8_t *end,unsigned rows)
{
    uint32_t code=0,width=UINT32_MAX;
    for(unsigned k=0;k<4;k++)code=(code<<8)|(p<end?*p++:0u);
    unsigned a=0,b=0,c=0,step=(w+7u)/8u;
    memset(bits,0,step);bits+=step;
    for(unsigned y=1;y<=rows;y++){
        unsigned row=0;
        for(int i=(int)w-3;i>=0;i--){
            unsigned ctx=(row&7u)|((((a<<2)>>i)&31u)<<3)|
                ((((b<<1)>>i)&7u)<<8)|(((c>>i)&1u)<<11)|((unsigned)*zone++<<12);
            uint32_t split=(width>>14)*ink_prob[glyph_context[ctx]];
            row<<=1;
            unsigned bit=code>=split;
            if(bit){width-=split;code-=split;row|=1u;}
            else width=split;
            while(width<(1u<<24)){
                width<<=8;
                code=(code<<8)|(p<end?*p++:0u);
            }
        }
        uint32_t word=row<<(step*8u-w+1u);
        if(step==4)*bits++=(uint8_t)(word>>24);
        *bits++=(uint8_t)(word>>16);
        *bits++=(uint8_t)(word>>8);
        *bits++=(uint8_t)word;
        c=b;b=a;a=row;
    }
    memset(bits,0,step);
}
static inline void ink_decode(uint8_t *bits,unsigned w,const uint8_t *zone,const uint8_t *p,const uint8_t *end)
{
    ink_decode_upper(bits,w,zone,p,end,w-2u);
}
/* The 36 px face has a 34-bit interior. Keep wider history registers
 * local to this decoder: rare glyphs and menu text stay on the M33's
 * 32-bit path. Like ink_decode_upper, end-of-stream bits are zero. */
static inline void ink_decode36(uint8_t *bits,const uint8_t *zone,
                                const uint8_t *p,const uint8_t *end)
{
    uint32_t code=0,width=UINT32_MAX;
    for(unsigned k=0;k<4;k++)code=(code<<8)|(p<end?*p++:0u);
    uint64_t a=0,b=0,c=0;
    memset(bits,0,5);bits+=5;
    for(unsigned y=1;y<=34;y++){
        uint64_t row=0;
        for(int i=33;i>=0;i--){
            unsigned ctx=((unsigned)row&7u)|(((unsigned)((a<<2)>>i)&31u)<<3)|
                (((unsigned)((b<<1)>>i)&7u)<<8)|(((unsigned)(c>>i)&1u)<<11)|((unsigned)*zone++<<12);
            uint32_t split=(width>>14)*ink_prob[glyph_context[ctx]];
            row<<=1;
            if(code>=split){width-=split;code-=split;row|=1u;}
            else width=split;
            while(width<(1u<<24)){
                width<<=8;
                code=(code<<8)|(p<end?*p++:0u);
            }
        }
        /* One empty leading column, one empty trailing column, four pad bits. */
        for(int j=4;j>=0;j--)*bits++=(uint8_t)((row<<5)>>(8*j));
        c=b;b=a;a=row;
    }
    memset(bits,0,5);
}
static inline const uint8_t *ink_stream(unsigned id)
{
    const uint8_t *q=glyph_index+3*(id>>5);
    unsigned pos=q[0]+(q[1]<<8)+(q[2]<<16);
    for(unsigned i=id&~31u;i<id;i++)pos+=ink_glyph_tag(i)&63u;
    return glyph_bytes+pos;
}
/* A shared stroke is only a predictor. The target's own arithmetic
 * stream always determines the exact bit, including the differences.
 * At most one extra 72-byte decode. No recursion or new heap storage. */
static void ink_predicted(uint8_t *bits,const uint8_t *p,const uint8_t *end)
{
    unsigned tag=p[0]|(p[1]<<8),side=tag>>14;
    p+=2;
    unsigned index=INK_FIRST_CJK+(((tag&4095u)*(INK_GLYPH_COUNT-INK_FIRST_CJK))>>12);
    const uint8_t *base=ink_stream(index);
    uint8_t reference[72];

    static const uint8_t spans[]={7,10,14,18};
    unsigned span=spans[(tag>>12)&3u];
    unsigned start=side==3?22u-span:0u,stop=side==2?span:22u;
    unsigned lo=side==0?22u-span:0u,hi=side==1?span:22u;
    ink_decode_upper(reference,24,zone24,base,base+(ink_glyph_tag(index)&63u),stop);
    uint32_t code=0,width=UINT32_MAX;
    for(unsigned k=0;k<4;k++)code=(code<<8)|(p<end?*p++:0u);
    unsigned a=0,b=0,c=0,delta=0,prev=0,prior=0;
    const uint8_t *zone=zone24;
    memset(bits,0,3);bits+=3;
    for(unsigned y=0;y<22;y++){
        const uint8_t *r=reference+3*(y+1);
        bool active=y>=start && y<stop;
        unsigned donor=active?((r[0]<<15)|(r[1]<<7)|(r[2]>>1)):0;
        unsigned row=0,errors=0;
        for(int i=21;i>=0;i--){
            unsigned history=((a>>i)&124u)|((b>>i)&896u)|((c>>i)&1024u);
            unsigned ctx=(row&7u)|(history<<1)|((unsigned)*zone++<<12);
            unsigned pc=glyph_context[ctx],prob,guess=0;
            bool shared=active && (unsigned)i>=lo && (unsigned)i<hi;
            if(shared){
                guess=(donor>>i)&1u;
                unsigned bin=(guess?255u-pc:pc)>>2;
                unsigned up=((prev<<1)>>i)&7u,history=delta>>5;
                static const uint8_t score_lut[64]={0,5,2,7,2,7,2,7,2,7,4,9,4,9,4,9,3,8,5,10,5,10,5,10,5,10,7,12,7,12,7,12,2,7,4,9,4,9,4,9,2,7,4,9,4,9,4,9,5,10,7,12,7,12,7,12,5,10,7,12,7,12,7,12};
                unsigned score=score_lut[(up<<3)|(errors&7u)]+((prior>>i)&1u)+(history>6u?6u:history);
                unsigned equal=ink_equal[(score>15u?15u:score)*64u+bin];
                prob=guess?16384u-equal:equal;
            }else prob=ink_prob[pc];
            uint32_t split=(width>>14)*prob;
            row<<=1;
            unsigned bit=code>=split;
            if(bit){width-=split;code-=split;row|=1u;}
            else width=split;
            if(shared){
                unsigned e=guess^bit;
                errors=(errors<<1)|e;
                delta=delta-(delta>>5)+(e<<5);
            }
            while(width<(1u<<24)){
                width<<=8;
                code=(code<<8)|(p<end?*p++:0u);
            }
        }
        prior=prev;prev=errors<<lo;
        *bits++=(uint8_t)(row>>15);*bits++=(uint8_t)(row>>7);*bits++=(uint8_t)(row<<1);
        c=b<<2;b=a<<4;a=row<<4;
    }
    memset(bits,0,3);
}
static inline void ink_unpack_glyph(uint8_t bits[72],unsigned id)
{
    if(id>=INK_GLYPH_COUNT)id='?'-32;
    unsigned tag=ink_glyph_tag(id);
    const uint8_t *p=ink_stream(id),*end=p+(tag&63u);
    if(tag&64u)ink_predicted(bits,p,end);
    else ink_decode(bits,24,zone24,p,end);
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
typedef struct {
    const uint8_t *rows,*runs;
    const uint16_t *index;
} ink_latin_t;
static inline void ink_unpack_latin(uint8_t *dst,const ink_latin_t *face,unsigned index,unsigned h)
{
    const uint8_t *p=face->runs+face->index[index];
    const uint8_t *end=face->runs+face->index[index+1];
    unsigned pitch=(h+15u)/16u;
    while(p<end){
        unsigned tag=*p++,id,n;
        if(tag<192){
            id=tag<96?tag:tag-96;
            n=1+(tag>=96);
        }else{
            id=((tag&1u)<<8)|*p++;
            n=1+((tag-192u)>>1);
        }
        const uint8_t *src=face->rows+id*pitch;
        do{
            *dst++=*src;
            if(pitch>1)*dst++=src[1];
            if(pitch>2)*dst++=src[2];
        }while(--n);
    }
}
/* Rectangles are half-open. ceil(bound * size / source) reproduces
 * the previous integer nearest-neighbour sample exactly at every size. */
static inline unsigned ink_ceil(unsigned edge,unsigned size,unsigned source)
{
    return (edge*size+(source-1u))/source;
}
/* Fixed-size monochrome assets. Decode directly over the
 * next framebuffer row, consulting only the completed row above it.
 * The range stream has an implicit zero tail just like a glyph. */
static inline bool ink_unpack_bitmap(uint8_t *dst,unsigned stride,unsigned pitch,unsigned rows,const uint8_t *codes,unsigned len)
{
    if(!dst || !codes || len<260u || !pitch || pitch>stride || stride>60u || !rows || rows>800u)return false;
    const uint8_t *p=codes+256,*end=codes+len;
    uint32_t code=0,width=UINT32_MAX;
    for(unsigned k=0;k<4;k++)code=(code<<8)|*p++;
    for(unsigned y=0;y<rows;y++){
        unsigned row=0;
        for(unsigned j=0;j<pitch;j++){
            unsigned up=0;
            if(y){
                const uint8_t *above=dst-stride;
                up=(unsigned)above[0]<<8;
                if(j)up|=(unsigned)above[-1]<<16;
                if(j+1<pitch)up|=above[1];
            }
            for(unsigned i=10;i>=3;i--){
                unsigned ctx=(row&7u)|((up>>i)&248u);
                uint32_t split=(width>>14)*ink_prob[codes[ctx]];
                row<<=1;
                if(code>=split){code-=split;width-=split;row|=1u;}
                else width=split;
                while(width<(1u<<24)){
                    width<<=8;code=(code<<8)|(p<end?*p++:0u);
                }
            }
            *dst++=(uint8_t)row;
        }
        if(y+1<rows)dst+=stride-pitch;
    }
    return p==end;
}
static inline bool ink_unpack_strip(uint8_t *dst,unsigned pitch,unsigned rows,const uint8_t *codes,unsigned len)
{
    return ink_unpack_bitmap(dst,60,pitch,rows,codes,len);
}
