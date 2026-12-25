#pragma once
/* Experimental still-image path for PCB1 / EPD0426A02 only.
 * Method reference: https://github.com/jrymk/epepd (EpGreyscaleDisplay).
 * Independent implementation. Neither the panel voltages nor the
 * 3.7-inch LUT and optical calibration are imported from that project.
 *
 * Each display activation can select four histories. A six-bit exposure
 * is three base-four digits. Use two extra complementary transfers
 * BEFORE the reset. The middle transfer folds its own complement and
 * the reset into the first of the three forward digits. In the nominal
 * phase count, every pixel receives 63 white and 63 black units plus
 * paired conditioning, irrespective of its shade. The count is NOT a
 * measurement of charge, optical output or lifetime. No partial update.
 */
#include <stdint.h>
#include <string.h>
enum { GC16_BYTES=48000, GC16_N=5, GC16_LUT_BYTES=105 };
typedef struct ink_gc16 {
    /* The other two planes are the existing high and low UI buffers. */
    uint8_t fine[2][GC16_BYTES];
    uint8_t mask[GC16_BYTES];
} ink_gc16_t;

/* Starting hypothesis only: nearest integer to -12 ln(1-i/15) for
 * steps 0..14 and the longest exposure for paper white. No claim of
 * perceptually uniform spacing. Only this table depends on calibration. */
static const uint8_t ink16_exposure[16]={
    0,1,2,3,4,5,6,8,9,11,13,16,19,24,32,63
};
static inline unsigned ink16_shift(unsigned pass)
{
    return (pass<2u?pass:4u-pass)*2u;
}
/* VS fields are A B C D, most significant pair first. '10' selects
 * the vendor's existing VSL. End every active group at VSS. */
static inline uint8_t ink16_light(unsigned digit)
{
    uint8_t v=0;
    for(unsigned p=0;p<digit;p++)v|=(uint8_t)(2u<<(2u+2u*p));
    return v;
}
static inline void ink16_lut(uint8_t *out,unsigned pass)
{
    unsigned weight=1u<<ink16_shift(pass);
    memset(out,0,GC16_LUT_BYTES);
    for(unsigned i=0;i<4;i++){
        uint8_t *vs=out+10*i;
        vs[0]=ink16_light(pass<=2u?3u-i:i);
        if(pass==2){
            /* Finish the complementary prefix before a common reference.
             * Group the same six 16+1 strokes by polarity. A 16-tick
             * reversal no longer cuts each trip to the same rail short.
             * End on the original black reference before writing shade. */
            vs[1]=0x40;
            vs[2]=0x80;
            vs[3]=0x40;
            vs[4]=ink16_light(i);
        }
    }
    out[50]=out[51]=out[52]=(uint8_t)weight;
    out[53]=1;
    if(pass==2){
        /* 48 dark, 48 light, 63 dark, independent of old and new pixels.
         * Same count and individual pulse limits as the original version. */
        out[55]=16;out[56]=1;out[59]=2;
        memcpy(out+60,out+55,5);
        out[65]=21;out[66]=1;out[69]=2;
        memcpy(out+70,out+50,5);
    }
    /* 480 scanned gates. Never mix timing codes inside matched pairs. */
    memset(out+100,0x88,5);
}

/* Decode 32 pixels in parallel. R26 receives the most significant bit
 * of the digit, R24 the other. Unlike the factory 4G table, row zero
 * represents the smallest digit. One reusable scratch plane, no extra
 * pass-sized framebuffers, and no assumptions about source alignment. */
static inline void ink16_mask(ink_gc16_t *g,const uint8_t *a,const uint8_t *b,unsigned bit)
{
    uint16_t codes=0;
    for(unsigned k=0;k<16;k++)if(ink16_exposure[k]&(1u<<bit))codes|=(uint16_t)(1u<<k);
    unsigned i0=codes&15u,i1=(codes>>4)&15u,i2=(codes>>8)&15u,i3=codes>>12;
    for(unsigned j=0;j<GC16_BYTES;j+=4){
        uint32_t x,y,z,w,r;
        memcpy(&x,a+j,4);memcpy(&y,b+j,4);
        memcpy(&z,g->fine[0]+j,4);memcpy(&w,g->fine[1]+j,4);
        /* A four-bit subset of the fine codes is a Boolean function of
         * z and w. Pick the four functions once per 32 pixels instead of
         * testing all 16 shade indices for each word. For ink and paper
         * every bit in the exposure agrees with the source. */
        if(x==y && x==z && x==w)r=x;
        else{
            const uint32_t fn[]={0,~z&~w,~z&w,~z,z&~w,~w,z^w,~(z&w),
                                 z&w,~(z^w),w,~z|w,z,z|~w,z|w,UINT32_MAX};
            r=(~x&((~y&fn[i0])|(y&fn[i1])))|(x&((~y&fn[i2])|(y&fn[i3])));
        }
        memcpy(g->mask+j,&r,4);
    }
}
