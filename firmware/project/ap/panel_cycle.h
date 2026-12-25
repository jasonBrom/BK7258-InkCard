#pragma once
#include <stdint.h>
#include <stdbool.h>

/* All deadlines are relative to BUSY release, not the beginning of a
 * frame. During a hold the normal task still handles USB, HA and keys.
 * There is no persisted intent and a failed flash is never repeated. */
enum { PAPER_PASSES=6, PAPER_HOLD_MS=3000 };
typedef struct {
    uint32_t ended;
    uint8_t shown;
    bool active,usb,cancel;
} paper_cycle_t;

static inline void paper_begin(paper_cycle_t *c,bool usb)
{
    *c=(paper_cycle_t){.active=true,.usb=usb};
}
static inline uint32_t paper_wait(const paper_cycle_t *c,uint32_t now)
{
    if(!c->active)return UINT32_MAX;
    uint32_t age=now-c->ended;
    return !c->shown || c->cancel || age>=PAPER_HOLD_MS?0:PAPER_HOLD_MS-age;
}
static inline uint8_t paper_color(const paper_cycle_t *c)
{
    return (c->shown&1u)?0xff:0;
}
static inline void paper_ended(paper_cycle_t *c,uint32_t now)
{
    c->ended=now;
    ++c->shown;
}
typedef enum { PAPER_OFF, PAPER_ABORT, PAPER_WAIT, PAPER_DRAW, PAPER_DONE } paper_step_t;
static inline paper_step_t paper_step(paper_cycle_t *c,uint32_t now,bool allowed,bool usb)
{
    if(!c->active)return PAPER_OFF;
    if(c->cancel || !allowed || c->usb!=usb){c->active=false;return PAPER_ABORT;}
    if(paper_wait(c,now))return PAPER_WAIT;
    if(c->shown<PAPER_PASSES)return PAPER_DRAW;
    c->active=false;
    return PAPER_DONE;
}

static inline uint32_t panel_rest_wait(uint32_t now,uint32_t since,unsigned minutes)
{
    if(!minutes)return UINT32_MAX;
    uint32_t period=minutes*60000u,elapsed=now-since;
    return elapsed>=period?0:period-elapsed;
}
