#pragma once
/* Offline-style halftoning on the card. Output is always 1 bit; this
 * never selects a different waveform, VCOM or supply setting. */
#include "terminal.h"
#include "ink_halftone.h"
#include <string.h>

typedef struct {
    const uint8_t *bits;
    unsigned w,h,depth; /* MSB first; packed 1, packed 4 or luma 8 */
} photo_source_t;
enum { PHOTO_ERR_WIDTH=484, PHOTO_ERR_ROWS=3 };
typedef struct { int16_t row[PHOTO_ERR_ROWS][PHOTO_ERR_WIDTH]; } photo_errors_t;

static inline unsigned print_sample(const uint8_t *p,unsigned depth,unsigned x)
{
    if(depth==8)return p[x];
    if(depth==4)return ((p[x>>1]>>((x&1u)?0:4))&15u)*17u;
    return (p[x>>3]&(128u>>(x&7)))?255u:0u;
}
static inline unsigned photo_luma(photo_source_t src,unsigned x,unsigned y)
{
    return print_sample(src.bits+y*((src.w*src.depth+7u)/8u),src.depth,x);
}
static inline unsigned photo_min(unsigned a,unsigned b){return a<b?a:b;}
/* Integrate a destination cell over the exact source footprint. This also
 * retains thin edges when making a 312 x 520 print from a 1-bit upload. */
static unsigned photo_area(photo_source_t src,unsigned x,unsigned y,unsigned w,unsigned h)
{
    if(src.w==w && src.h==h)return photo_luma(src,x,y);
    unsigned x0=x*src.w,x1=x0+src.w,y0=y*src.h,y1=y0+src.h;
    unsigned sum=0,area=src.w*src.h;
    for(unsigned sy=y0/h;sy*h<y1;sy++){
        unsigned bottom=photo_min((sy+1)*h,y1),top=sy*h>y0?sy*h:y0;
        for(unsigned sx=x0/w;sx*w<x1;sx++){
            unsigned right=photo_min((sx+1)*w,x1),left=sx*w>x0?sx*w:x0;
            sum+=photo_luma(src,sx,sy)*(right-left)*(bottom-top);
        }
    }
    return (sum+area/2)/area;
}
/* Common 480 x 800 masters shrink by 10:9 (mat) or 5:4 (caption).
 * Each destination interval overlaps exactly two source columns and
 * two rows. The integer weights are the same area integral as above.
 * Carry one vertical sum between adjacent pixels. Finish the source row
 * before writing the packed row so an in-place mono shrink remains safe. */
static inline void print_panel_row(uint8_t *out,photo_source_t src,unsigned y,unsigned r)
{
    unsigned sy=y+y/r,top=r-y%r,bottom=r+1-top,area=(r+1)*(r+1);
    unsigned stride=60*src.depth;
    const uint8_t *a=src.bits+sy*stride,*b=a+stride;
    for(unsigned x=0;x<480;x+=r+1){
        unsigned left=print_sample(a,src.depth,x)*top+print_sample(b,src.depth,x)*bottom;
        for(unsigned j=1;j<=r;j++){
            unsigned right=print_sample(a,src.depth,x+j)*top+print_sample(b,src.depth,x+j)*bottom;
            *out++=(uint8_t)((left*(r+1-j)+right*j+area/2)/area);
            left=right;
        }
    }
}
/* Integer error diffusion. Row parity mirrors the kernel. Two guard
 * cells per side absorb edge error; arithmetic also matches JS and Java. */
static bool photo_raster(uint8_t *dst,unsigned pitch,unsigned w,unsigned h,
                         photo_source_t src,unsigned mode,photo_errors_t *e)
{
    if(!src.bits || !dst || !w || !h || w>480 || h>800 || pitch<(w+7)/8 ||
       !src.w || !src.h || src.w>4096 || src.h>4096 || src.w*src.h>4194304u ||
       (src.depth!=1 && src.depth!=4 && src.depth!=8) ||
       mode<PRINT_DIFFUSE || mode>PRINT_INK)return false;
    bool flow=mode==PRINT_DIFFUSE || mode==PRINT_ATKINSON;
    if(flow && !e)return false;
    if(flow)memset(e,0,sizeof *e);
    static const uint8_t matrix[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
    /* A one-bit source already contains a halftone. Keep its original
     * area reprint and the two compressed factory previews bit-exact. */
    bool smooth=mode==PRINT_DIFFUSE && src.depth!=1;
    unsigned n=(w+7)/8;
    unsigned ratio=src.w!=480 || src.h!=800?0:w==432 && h==720?9:w==384 && h==640?4:0;
    uint8_t reduced[432];
    for(unsigned y=0;y<h;y++){
        if(ratio)print_panel_row(reduced,src,y,ratio);
        int16_t *r=flow?e->row[y%3]:NULL,*next=flow?e->row[(y+1)%3]:NULL;
        int step=flow && (y&1u)?-1:1;
        uint32_t phase=0x9e3779b9u*(y+1u);
        uint8_t line[60];
        memset(line,255,n);
        for(unsigned j=0;j<w;j++){
            unsigned x=step>0?j:w-j-1;
            int k=(int)x+2;
            int tone=ratio?(int)reduced[x]:(int)photo_area(src,x,y,w,h);
            if(smooth){
                if(ink_diffuse(tone,r+k,next+k,step,&phase))line[x/8]&=(uint8_t)~(128u>>(x&7u));
                continue;
            }
            if(flow)tone+=r[k]/16;
            int pivot=mode==PRINT_BAYER?8+16*matrix[(y%4)*4+(x%4)]:128;
            if(tone<pivot)line[x/8]&=(uint8_t)~(128u>>(x&7u));
            if(!flow)continue;
            int err=tone-(tone>=128?255:0);
            if(mode==PRINT_DIFFUSE){
                r[k+step]+=7*err;
                next[k-step]+=3*err;next[k]+=5*err;next[k+step]+=err;
            }else{
                r[k+step]+=2*err;r[k+2*step]+=2*err;
                next[k-step]+=2*err;next[k]+=2*err;next[k+step]+=2*err;
                e->row[(y+2)%3][k]+=2*err;
            }
        }
        if(flow)memset(r,0,sizeof e->row[0]);
        memcpy(dst+y*pitch,line,n);
    }
    return true;
}
