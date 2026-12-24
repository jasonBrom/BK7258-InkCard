#pragma once
/* The wire bitmap is MSB first. Native book decoders may append a compact
 * continuous-tone source. A smaller view always starts there, never by
 * thresholding the dots of a larger view. Also handles old one-bit ICV1. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
enum { INK_JACKET_W=384, INK_JACKET_H=400 };
typedef struct {
    int16_t err[2][INK_JACKET_W+2];
    uint8_t gray[3][INK_JACKET_W],bits[INK_JACKET_W/8];
} jacket_filter_t;

typedef struct {
    const uint8_t *bits,*tone;
    unsigned sw,sh,w,h;
} jacket_source_t;

static inline unsigned jacket_light(const jacket_source_t *a,unsigned x,unsigned y)
{
    if(!a->tone){
        unsigned pitch=(a->sw+7u)>>3;
        return a->bits[y*pitch+(x>>3)]&(128u>>(x&7u))?255u:0;
    }
    unsigned i=y*a->sw+x;
    return ((a->tone[i>>1]>>((i&1)*4))&15)*17;
}
/* Exact box integration: all areas are expressed in integer units of
 * 1/(w*h) of a source pixel, including fractional first/last columns. */
static inline void jacket_sample(uint8_t *out,const jacket_source_t *a,unsigned y)
{
    if(a->sw==a->w && a->sh==a->h){
        for(unsigned x=0;x<a->w;x++)out[x]=(uint8_t)jacket_light(a,x,y);
        return;
    }
    unsigned den=a->sw*a->sh,top=y*a->sh,end=top+a->sh;
    for(unsigned x=0;x<a->w;x++){
        unsigned left=x*a->sw,right=left+a->sw,total=0;
        for(unsigned j=top/a->h;j*a->h<end;j++){
            unsigned b=(j+1)*a->h,t=j*a->h;
            unsigned dy=(b<end?b:end)-(t>top?t:top);
            for(unsigned i=left/a->w;i*a->w<right;i++){
                unsigned l=i*a->w,r=l+a->w;
                unsigned dx=(r<right?r:right)-(l>left?l:left);
                total+=jacket_light(a,i,j)*dx*dy;
            }
        }
        out[x]=(uint8_t)((total+den/2)/den);
    }
}
/* Run sequentially from y=0. No global RNG or frame-dependent phase:
 * redrawing unchanged artwork never flips dots or consumes an EPD update. */
static inline const uint8_t *jacket_row(jacket_filter_t *f,const jacket_source_t *a,
                                        unsigned y,bool solid)
{
    if(!y){
        memset(f->err,0,sizeof f->err);
        jacket_sample(f->gray[0],a,0);
    }
    if(y+1<a->h)jacket_sample(f->gray[(y+1)%3],a,y+1);
    const uint8_t *row=f->gray[y%3],*above=y?f->gray[(y-1)%3]:row;
    const uint8_t *below=y+1<a->h?f->gray[(y+1)%3]:row;
    int16_t *cur=f->err[y&1]+1,*next=f->err[1-(y&1)]+1;
    memset(next-1,0,sizeof f->err[0]);
    memset(f->bits,255,(a->w+7u)/8u);
    int dir=(y&1)?-1:1,x=dir>0?0:(int)a->w-1,carry=0;
    uint32_t phase=0x9e3779b9u*(y+1u);
    for(unsigned n=0;n<a->w;n++,x+=dir){
        int c=row[x],l=x?row[x-1]:c,r=(unsigned)x+1<a->w?row[x+1]:c;
        int edge=4*c-l-r-above[x]-below[x];
        /* Reserve solid paper and ink for lettering. Limit edge gain to
         * avoid a dark ring around sharp strokes in scanned artwork. */
        edge/=6;
        int v=c+(c-128)/5+(edge<-24?-24:edge>24?24:edge);
        bool black;
        if(solid || v<=0 || v>=255){
            black=v<128;
            carry=0;
        }else{
            /* Serpentine error diffusion with small deterministic threshold
             * modulation breaks up flat gray grids without adding grain to
             * either endpoint. Error taps are mirrored on the return pass. */
            phase^=phase<<13;phase^=phase>>17;phase^=phase<<5;
            int adjusted=v+(cur[x]+carry)/16;
            black=adjusted<112+(int)(phase>>27);
            int e=adjusted-(black?0:255);
            carry=7*e;next[x-dir]+=3*e;next[x]+=5*e;next[x+dir]+=(int16_t)e;
        }
        if(black)f->bits[x>>3]&=(uint8_t)~(128u>>(x&7));
    }
    return f->bits;
}
