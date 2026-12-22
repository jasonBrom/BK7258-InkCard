#pragma once
#include "ink_change.h"

/* A direction change starts a new stroke of up to N steps. A separate
 * signed count limits net nominal drive over the entire rapid session to
 * [-N,+N] at each pixel, referenced to the factory base image. This says
 * nothing about charge, voltage symmetry or optical contrast. */
typedef struct {uint32_t a,b,c;} ink_sum_t;
typedef struct {
    uint32_t lo[BADGE_FB_SIZE/4],hi[BADGE_FB_SIZE/4];
    ink_sum_t sum[BADGE_FB_SIZE/4];
} ink_phase_t;
typedef struct { unsigned moved,continued; bool more,outside; } ink_work_t;
static inline unsigned ink_rounds(unsigned gear)
{
    return gear>=1u && gear<=3u?gear+1u:1u;
}
static inline unsigned ink_units(unsigned rounds)
{
    return rounds==2?8u:rounds==3?5u:rounds==4?4u:0u;
}
/* Bit-sliced addition, 32 pixels per word. A white pulse counts +1,
 * black -1. Endpoints -4 and +4 both encode as 100 modulo 8. On contact
 * we cancel the remaining stroke. Only a reversal can restart it, with
 * the direction supplied by the NEW bit. The next step necessarily moves
 * inward, making those two encodings unambiguous. No PSRAM traffic on
 * stationary words with no steps pending. */
static inline uint32_t ink_walk(unsigned n,uint32_t diff,uint32_t goal,
                                uint32_t *lo,uint32_t *hi,ink_sum_t *sum)
{
    uint32_t l=*lo,h=*hi,d=diff|l|h;
    uint32_t a=sum->a,b=sum->b,c=sum->c;
    uint32_t t=d&~(a^goal);
    c^=t&~(b^goal);b^=t;a^=d;
    sum->a=a;sum->b=b;sum->c=c;
    uint32_t stop=n==4u?(c&~b&~a):n==3u?((b^c)&a):(b&~a);
    /* Reload N-1 after a flip. Otherwise decrement 0..3, with a
     * saturating zero. Always stop at either signed limit. */
    uint32_t stable=h&~diff;
    *lo=((stable&~l)|(n==3u?0u:diff))&~stop;
    *hi=((stable&l)|(n==2u?0u:diff))&~stop;
    return d;
}
/* After the CRC gate, shown can temporarily hold the 26h drive plane.
 * On success the caller restores the real target. On any failed write
 * the caller invalidates both histories. No change is made for a real
 * duplicate unless at least one pixel still needs a step. */
static inline ink_work_t ink_prepare(ink_phase_t *s,uint8_t *old,const uint8_t *target,
                                      unsigned n,bool sprite)
{
    ink_work_t w={0};
    enum { BEGIN=376u*60/4, END=549u*60/4 };
    unsigned from=sprite?BEGIN:0,until=sprite?END:BADGE_FB_SIZE/4;
    for(unsigned i=from;i<until;i++){
        uint32_t a,b;
        memcpy(&a,old+i*4,4);
        memcpy(&b,target+i*4,4);
        uint32_t flip=a^b;
        if(!(flip|s->lo[i]|s->hi[i]))continue;
        uint32_t d=ink_walk(n,flip,b,&s->lo[i],&s->hi[i],&s->sum[i]);
        uint32_t before=b^d;
        memcpy(old+i*4,&before,4);
        w.moved+=ink_count(flip);
        w.continued+=ink_count(d&~flip);
        if(s->lo[i]|s->hi[i]){
            w.more=true;
            if(i<BEGIN || i>=END)w.outside=true;
        }
    }
    return w;
}
