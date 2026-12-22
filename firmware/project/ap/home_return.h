#pragma once
#include <stdint.h>
#include <stdbool.h>

/* Coalesce the first real LP sample after a page return. Never extend
 * a pending input, synthesize content or request a second full drive. */
typedef struct {
    uint32_t completed,serial,delay;
    bool away,armed;
} home_return_t;

static inline void home_return_painted(home_return_t *s,bool ok,bool home,bool full,bool eligible,
                                       uint32_t done,uint32_t published,uint32_t serial)
{
    bool returned=home && (s->away || full);
    s->away=ok && !home;
    s->armed=ok && returned && eligible;
    if(!s->armed)return;
    uint32_t age=serial?done-published:1950u;
    if(age>=6000u){s->armed=false;return;}
    uint32_t delay=age>=1950u?1200u:3150u-age;
    s->delay=delay>2400u?2400u:delay;
    s->completed=done;
    s->serial=serial;
}
static inline uint32_t home_return_wait(const home_return_t *s,uint32_t now)
{
    if(!s->armed)return UINT32_MAX;
    uint32_t elapsed=now-s->completed;
    return elapsed<s->delay?s->delay-elapsed:0;
}
static inline bool home_return_due(home_return_t *s,bool eligible,uint32_t now)
{
    if(!eligible)s->armed=false;
    if(home_return_wait(s,now))return false;
    s->armed=false;
    return now-s->completed<=3400u;
}
