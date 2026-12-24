#pragma once
/* The wire bitmap is MSB first. Native book decoders may append a compact
 * continuous-tone source. A smaller view always starts there, never by
 * thresholding the dots of a larger view. Also handles old one-bit ICV1. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "ink_halftone.h"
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
/* Native decoding borrows the future one-bit output as a fifth bit of
 * precision. Consume each row before its storage is overwritten. The
 * thumbnail cache is updated from the decoded row after scanning it. */
static inline void jacket_read(uint8_t *out,const jacket_source_t *a,unsigned y,
                               const uint8_t *extra)
{
    if(!extra){jacket_sample(out,a,y);return;}
    const uint8_t *low=extra+y*((a->w+7u)>>3);
    for(unsigned x=0;x<a->w;x++){
        unsigned i=y*a->w+x;
        unsigned high=(a->tone[i>>1]>>((i&1)*4))&15u;
        unsigned v=high*2+((low[x>>3]>>(7-(x&7)))&1u);
        out[x]=(uint8_t)((v*255u+15u)/31u);
    }
}

/* Keep the mean when reducing the decoded row to the thumbnail cache.
 * Mirror make_album.py. An odd-width row shares a byte with its neighbour. */
static inline void jacket_retain(uint8_t *tone,const uint8_t *light,unsigned w,unsigned y)
{
    unsigned carry=(((0x9e3779b9u*(y+1u))>>16)*17u)>>16;
    for(unsigned j=0;j<w;j++){
        unsigned x=(y&1u)?w-1-j:j,at=y*w+x,shift=(at&1u)*4u;
        unsigned v=light[x]+carry,q=v/17u;
        carry=v-q*17u;
        /* Do not dither across the line-art mode's binary threshold. */
        if(light[x]>119 && light[x]<136)q=(light[x]+8u)/17u;
        uint8_t *p=tone+(at>>1);
        *p=(uint8_t)((*p&~(15u<<shift))|(q<<shift));
    }
}

/* Run sequentially from y=0. No global RNG or frame-dependent phase:
 * redrawing unchanged artwork never flips dots or consumes an EPD update. */
static inline const uint8_t *jacket_scan(jacket_filter_t *f,const jacket_source_t *a,
                                         unsigned y,bool solid,const uint8_t *extra)
{
    if(!y){
        memset(f->err,0,sizeof f->err);
        jacket_read(f->gray[0],a,0,extra);
    }
    if(y+1<a->h)jacket_read(f->gray[(y+1)%3],a,y+1,extra);
    const uint8_t *row=f->gray[y%3],*above=y?f->gray[(y-1)%3]:row;
    const uint8_t *below=y+1<a->h?f->gray[(y+1)%3]:row;
    int16_t *cur=f->err[y&1]+1,*next=f->err[1-(y&1)]+1;
    memset(next-1,0,sizeof f->err[0]);
    memset(f->bits,255,(a->w+7u)/8u);
    int dir=(y&1)?-1:1,x=dir>0?0:(int)a->w-1;
    uint32_t phase=0x9e3779b9u*(y+1u);
    for(unsigned n=0;n<a->w;n++,x+=dir){
        int c=row[x],l=x?row[x-1]:c,r=(unsigned)x+1<a->w?row[x+1]:c;
        int laplace=4*c-l-r-above[x]-below[x];
        /* Keep small tone steps smooth. Only give an edge boost to
         * distinct strokes; never sharpen flat-field quantisation. */
        int edge=laplace/6;
        if(solid && laplace>=-68 && laplace<=68)edge=0;
        if(!solid && laplace>=-24 && laplace<=24)edge=-laplace/8;
        int v=c+(c-128)/5+(edge<-24?-24:edge>24?24:edge);
        if(!solid){
            if(v>0 && v<40)v=(v*v+20)/40;
            else if(v>215 && v<255)v=255-((255-v)*(255-v)+20)/40;
        }
        bool black=solid?v<128:ink_diffuse(v,cur+x,next+x,dir,&phase);
        if(black)f->bits[x>>3]&=(uint8_t)~(128u>>(x&7));
    }
    return f->bits;
}
static inline const uint8_t *jacket_row(jacket_filter_t *f,const jacket_source_t *a,
                                        unsigned y,bool solid)
{
    return jacket_scan(f,a,y,solid,NULL);
}
