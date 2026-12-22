#pragma once
/* Heuristics for this one-bit framebuffer, not an optical measurement.
 * A set bit is white. Count black that must be removed separately from
 * all reversals. Never infer either from the RAM window byte count.
 * No history framebuffer, sensor read, or floating point operation. */
#include "board_io.h"
#include <string.h>
enum { INK_DOTS=BADGE_FB_SIZE*8u, INK_SETTLE_MS=1600u,
       INK_RETIRE=INK_DOTS/3u, INK_DENSE=INK_DOTS/4u,
       INK_PICTURE=INK_DOTS/10u, INK_PICTURE_MS=1200u };
typedef struct { unsigned erased,flips; } ink_delta_t;
static inline unsigned ink_count(uint32_t v)
{
    v=v-((v>>1)&0x55555555u);
    v=(v&0x33333333u)+((v>>2)&0x33333333u);
    return (((v+(v>>4))&0x0f0f0f0fu)*0x01010101u)>>24;
}
static inline ink_delta_t ink_delta(const uint8_t *before,const uint8_t *after)
{
    _Static_assert(BADGE_FB_SIZE%4u==0,"whole words");
    ink_delta_t v={0};
    for(unsigned i=0;i<BADGE_FB_SIZE;i+=4){
        uint32_t old,next;
        memcpy(&old,before+i,4);memcpy(&next,after+i,4);
        if(old==next)continue;
        v.erased+=ink_count(~old&next);
        v.flips+=ink_count(old^next);
    }
    return v;
}
/* A portrait negative and a dark picture being cleared should use the
 * controller's stock waveform. The ink-heavy profile uses that path for
 * ordinary page replacements too. Prior experimental ink is then cleaned
 * by the same F7 path that protects a return to standard operation. */
static inline bool ink_picture(ink_delta_t d)
{
    return d.erased>=INK_PICTURE || d.flips>=INK_PICTURE*2u;
}
static inline bool ink_factory(ink_delta_t d,unsigned policy)
{
    return d.erased>=INK_DENSE || d.flips>=INK_DOTS/2u ||
        ((policy&EPD_DEPTH) && (d.erased>=INK_DOTS/100u || d.flips>=INK_DOTS/20u));
}
/* Limit the optional two-phase conditioning pair to balanced, large
 * replacements. Always check the original request, before ink_text()
 * upgrades a dense text frame to a long pulse. The book, stream and
 * light settings are explicit controls and must remain unchanged. */
static inline bool ink_condition(ink_delta_t d,unsigned policy)
{
    return (policy&(EPD_BURST|EPD_RAPID))==(EPD_BURST|EPD_RAPID) &&
        !(policy&(EPD_CLEAN|EPD_PLAY|EPD_DEPTH|EPD_LIGHT|EPD_STREAM|EPD_USB_READ|
                  EPD_AWAKE_READ|EPD_AWAKE_CHAT)) &&
        !ink_factory(d,policy) && (d.erased>=INK_DOTS/100u || d.flips>=INK_DOTS/20u);
}
/* The shorter page pulse is only for sparse glyphs and indicators.
 * Whole lines, dense page changes and moving selection blocks use 16. */
static inline unsigned ink_text(ink_delta_t d,unsigned type)
{
    return d.erased>=INK_DOTS/200u || d.flips>=INK_DOTS/40u?0u:type;
}
/* Single-pass settings, also used on allocation failure. A shorter
 * per-step pulse is selected only with a valid progress buffer. */
static inline unsigned ink_drive(bool play,unsigned text,unsigned gear)
{
    static const uint8_t game[]={14,12,10,9,16};
    if(gear>=sizeof game)return 0;
    return play?game[gear]:text==EPD_LIGHT?9u:text==EPD_STREAM?12u:16u;
}
