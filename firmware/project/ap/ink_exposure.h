#pragma once
#include "ink_change.h"

/* Idle maintenance for sensor updates. Rate the fraction of a 32 x 16
 * tile reversed by each frame. Eight solid inversions still reach the
 * limit. Thin digit changes contribute less than a dark panel flipping
 * to white. Absolute activation and total flip budgets are independent.
 * A scheduling heuristic, not a measurement of ghosting. */
enum {
    EX_COLS=BADGE_W/32, EX_ROWS=BADGE_H/16,
    EX_LIMIT=8*32*16
};
typedef struct {
    uint16_t tile[EX_ROWS][EX_COLS];
    uint16_t peak;
} ink_exposure_t;
static inline unsigned ink_tile_cost(unsigned flips)
{
    /* ceil(512 * (flips / 512)^3), 0..512, unsigned 32-bit. */
    return (flips*flips*flips+262143u)>>18;
}
/* Preview a threshold crossing without charging a frame that has not
 * reached BUSY release. No shadow map or second framebuffer is needed. */
static inline unsigned ink_peak(const ink_exposure_t *e,const uint8_t *last,
                                const uint8_t *next,ink_exposure_t *commit)
{
    _Static_assert(BADGE_W%32==0 && BADGE_H%16==0,"whole tiles");
    unsigned peak=e->peak;
    if(peak>=EX_LIMIT)return peak;
    for(unsigned i=0;i<EX_ROWS;i++){
        uint16_t flips[EX_COLS]={0};
        for(unsigned y=0;y<16;y++){
            for(unsigned j=0;j<EX_COLS;j++,last+=4,next+=4){
                uint32_t a,b;
                memcpy(&a,last,4);memcpy(&b,next,4);
                if(a!=b)flips[j]+=(uint16_t)ink_count(a^b);
            }
        }
        for(unsigned j=0;j<EX_COLS;j++){
            if(!flips[j])continue;
            uint16_t sum=(uint16_t)(e->tile[i][j]+ink_tile_cost(flips[j]));
            if(commit)commit->tile[i][j]=sum;
            if(sum>peak)peak=sum;
        }
    }
    return peak;
}
static inline void ink_expose(ink_exposure_t *e,const uint8_t *last,const uint8_t *next)
{
    e->peak=(uint16_t)ink_peak(e,last,next,e);
}
