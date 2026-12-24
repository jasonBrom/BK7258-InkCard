#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Optimised on synthetic gray patches. Index by distance to paper/ink,
 * in eight-code bands. The fourth diffusion weight is implicit: the
 * sum is always 16, with rounding residue going directly below.
 * Each entry is {forward, below-behind, below-ahead, threshold spread}. */
static inline bool ink_diffuse(int v,int16_t *at,int16_t *below,int step,uint32_t *state)
{
    static const uint8_t taps[16][4]={
        {9,3,1,4},{8,6,1,4},{8,6,1,4},{6,4,1,4},
        {6,7,2,4},{7,5,0,4},{5,5,1,8},{7,7,1,4},
        {6,7,2,8},{6,3,0,8},{5,4,1,13},{6,5,0,4},
        {7,4,0,4},{8,4,0,4},{6,5,0,4},{6,4,1,28}
    };
    /* Keep pure ink and paper exact. Forward residual light through them:
     * stopping it would erase rare highlights in a 4-bit shadow. */
    bool solid=v<=0 || v>=255;
    if(solid){
        if(!*at)return v<=0;
        v=v<=0?0:255;
    }
    const uint8_t *k=taps[(v<128?v:255-v)>>3];
    uint32_t phase=*state;
    phase^=phase<<13;phase^=phase>>17;phase^=phase<<5;
    *state=phase;
    int threshold=128-k[3]+(int)(((phase>>24)*k[3])>>7);
    int q=v*16+*at;
    bool black=solid?v==0:q<threshold*16;
    int err=q-(black?0:255*16);
    /* Cap a rare overshoot at a transition between bands. At most three
     * contributions meet in the next row and one in the current row. */
    if(err>2656)err=2656;
    if(err<-2656)err=-2656;
    int front=(err*k[0]+8)>>4,back=(err*k[1]+8)>>4,ahead=(err*k[2]+8)>>4;
    at[step]+=front;
    below[-step]+=back;
    *below+=err-front-back-ahead;
    below[step]+=ahead;
    return black;
}
