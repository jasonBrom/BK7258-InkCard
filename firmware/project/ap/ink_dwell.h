#pragma once
#include "ink_change.h"

/* Track stationary *content*, separately from the cost of reversing
 * pixels. A battery icon changing must not make an old line of text
 * look new. No timer: inspect the old and next B/W frames at paint time.
 * 30 min and the two dot counts are heuristics, not panel specifications. */
enum {
    HOLD_X=BADGE_W/32, HOLD_Y=BADGE_H/16,
    HOLD_SECONDS=30u*60u, HOLD_REMOVED=512u, HOLD_FLIPS=1536u
};
typedef struct {
    uint32_t clock;
    uint16_t age[HOLD_Y][HOLD_X];
} ink_dwell_t;
typedef struct {
    uint16_t changed[HOLD_Y];
    unsigned erased,flips,oldest;
} ink_check_t;

static inline unsigned ink_seconds(const ink_dwell_t *h,uint32_t at)
{
    /* Unsigned difference also works across the RTOS millisecond wrap. */
    return (uint32_t)(at-h->clock)/1000u;
}
static inline ink_delta_t ink_check(const ink_dwell_t *h,uint32_t at,
                                    const uint8_t *old,const uint8_t *next,ink_check_t *p)
{
    _Static_assert(BADGE_W%32==0 && HOLD_X<=16 && BADGE_H%16==0,"whole tiles");
    unsigned seconds=ink_seconds(h,at);
    ink_delta_t d={0};
    for(unsigned row=0;row<HOLD_Y;row++){
        unsigned changed=0;
        for(unsigned y=0;y<16;y++){
            for(unsigned col=0;col<HOLD_X;col++,old+=4,next+=4){
                uint32_t a,b;
                memcpy(&a,old,4);memcpy(&b,next,4);
                if(a==b)continue;
                changed|=1u<<col;
                unsigned erased=ink_count(~a&b),flips=ink_count(a^b);
                d.erased+=erased;d.flips+=flips;
                unsigned age=h->age[row][col]+seconds;
                if(age>=HOLD_SECONDS){
                    p->erased+=erased;p->flips+=flips;
                    if(age>p->oldest)p->oldest=age;
                }
            }
        }
        p->changed[row]=(uint16_t)changed;
    }
    return d;
}
static inline bool ink_long_change(const ink_check_t *p)
{
    return p->erased>=HOLD_REMOVED || p->flips>=HOLD_FLIPS;
}
/* Commit only after acknowledged activation. A full refresh of the same
 * clock face is still the same content. Retire the whole cohort after a
 * dwell correction, a manual purge or loss of trusted binary history. */
static inline void ink_record(ink_dwell_t *h,uint32_t at,const ink_check_t *p)
{
    if(!p){
        memset(h,0,sizeof *h);h->clock=at;return;
    }
    unsigned secs=ink_seconds(h,at);
    h->clock+=secs*1000u;
    for(unsigned y=0;y<HOLD_Y;y++){
        for(unsigned x=0;x<HOLD_X;x++){
            unsigned a=h->age[y][x]+secs;
            h->age[y][x]=(p->changed[y]&(1u<<x))?0u:(a>UINT16_MAX?UINT16_MAX:(uint16_t)a);
        }
    }
}
