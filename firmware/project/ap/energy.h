#pragma once
#include <stdint.h>
#include <stdbool.h>

/* A saved preference is never a request to power off an active link.
 * The radio worker arbitrates the final transition with net_link_enter. */
enum { ENERGY_ECO, ENERGY_ONLINE, ENERGY_READER, ENERGY_COUNT };
enum { ENERGY_WIFI_GRACE_MS=90000u, ENERGY_RESERVE_WIFI_MS=18000u, ENERGY_DIM_MS=60000u, ENERGY_PAPER_MS=20000u,
       ENERGY_PAPER_WAKE_MS=30000u, ENERGY_LIVE_MS=60000u, ENERGY_PROBE_MS=12000u };
typedef struct {
    uint32_t wifi_at,used_at,paper_at;
    bool grace,quiet,paper,rest,reserve;
} energy_policy_t;

/* Latch elapsed deadlines: never compare a month-old timer with a wrapped
 * tick and accidentally turn the radio back on. */
static inline bool energy_wifi(energy_policy_t *p,uint32_t now,unsigned mode,
    bool usb,bool requested,bool used)
{
    if(used || usb || mode==ENERGY_ONLINE){
        p->used_at=now;p->quiet=false;
    }else if(!p->quiet && now-p->used_at>=ENERGY_DIM_MS)p->quiet=true;
    if(usb || requested || mode==ENERGY_ONLINE){
        p->wifi_at=now;p->grace=true;return true;
    }
    if(p->grace && now-p->wifi_at>=(p->reserve?ENERGY_RESERVE_WIFI_MS:ENERGY_WIFI_GRACE_MS))p->grace=false;
    return p->grace;
}
static inline bool energy_paper(energy_policy_t *p,uint32_t now,unsigned mode,bool eligible)
{
    if(!eligible || mode!=ENERGY_READER)p->paper=p->rest=false;
    else if(!p->paper){p->paper=true;p->paper_at=now;}
    else if(now-p->paper_at>=ENERGY_PAPER_MS)p->rest=true;
    return p->rest;
}
/* This governor changes presentation deadlines only. A stable room
 * must not decay BSEC calibration, thin out a log or hide a real event. */
enum { E_RATE_LIVE, E_RATE_ECO, E_RATE_STILL, E_RATE_TRACK, E_RATE_RESERVE };
enum { ENERGY_STILL_MS=300000u, ENERGY_FOLLOW_MS=45000u,
       ENERGY_VBAT_GAP_MS=20000u };
typedef struct {
    uint32_t change_at,voltage_at;
    uint8_t steady;
    bool started,following,reserve,qualification;
} energy_demand_t;
static inline void energy_voltage(energy_demand_t *p,uint32_t now,bool usb,unsigned mv)
{
    /* Scheduling hysteresis, not a charge percentage or a safety limit.
     * Call only on a fresh ADC conversion. Reject a lone load transient. */
    if(usb){p->reserve=p->qualification=false;return;}
    bool cross=mv>=2500u && mv<=4800u && (p->reserve?mv>=3730u:mv<=3550u);
    if(!cross){p->qualification=false;return;}
    uint32_t age=now-p->voltage_at;
    if(!p->qualification || age>90000u){p->voltage_at=now;p->qualification=true;}
    else if(age>=ENERGY_VBAT_GAP_MS){p->reserve=!p->reserve;p->qualification=false;}
}
static inline void energy_observe(energy_demand_t *p,uint32_t now,bool quiet,bool valid,bool changed)
{
    if(!quiet || !valid){
        p->started=p->following=false;p->steady=0;
    }else if(!p->started || changed){
        p->started=true;p->change_at=now;p->steady=0;p->following=changed;
    }else{
        if(p->steady<255)p->steady++;
        if(now-p->change_at>=ENERGY_FOLLOW_MS)p->following=false;
    }
}
static inline unsigned energy_rate(const energy_demand_t *p,uint32_t now,bool quiet)
{
    if(!quiet)return E_RATE_LIVE;
    if(p->following)return E_RATE_TRACK;
    if(p->reserve)return E_RATE_RESERVE;
    if(p->started && p->steady>=3 && now-p->change_at>=ENERGY_STILL_MS)return E_RATE_STILL;
    return E_RATE_ECO;
}
static inline uint32_t energy_live_ms(unsigned rate)
{
    return rate==E_RATE_RESERVE?180000u:rate==E_RATE_STILL?120000u:
        rate==E_RATE_TRACK?15000u:ENERGY_LIVE_MS;
}
static inline uint32_t energy_probe_ms(unsigned rate)
{
    return rate==E_RATE_TRACK?6000u:ENERGY_PROBE_MS;
}
static inline uint32_t energy_rest_wait(const energy_policy_t *p,uint32_t now)
{
    if(p->paper && !p->rest){
        uint32_t elapsed=now-p->paper_at;
        return elapsed<ENERGY_PAPER_MS?ENERGY_PAPER_MS-elapsed:1u;
    }
    return UINT32_MAX;
}
