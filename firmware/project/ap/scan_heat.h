#pragma once
#include "air_stable.h"

/* Extra, transient PCB heating after an HP sweep on this board. D is a
 * measured drop over the first 24 s of resumed LP, never an ambient set
 * point. Nominal residual as percent of D, conservative 31 s decay with
 * taper. Only the early 2.1.2 recording was used to fit the curve.
 * The ordinary 320 C / 100 ms heater correction remains separate. */
typedef struct {
    uint32_t start,pa;
    int16_t t0,prev_t,prior_t,setting;
    uint16_t h0,prev_h,prior_h;
    uint8_t step,drop,reason;
    bool usb,active;
} scan_heat_t;
enum { SH_RUNNING=0,SH_DONE,SH_RATE,SH_INPUT,SH_MODE,SH_PRESSURE,SH_INITIAL,
       SH_SLOPE,SH_ENVELOPE,SH_CHANGE,SH_GAIN,SH_CONTROL };
static inline int scan_heat_stop(scan_heat_t *s,unsigned reason)
{
    s->active=false;s->reason=(uint8_t)reason;return 0;
}
static inline void scan_heat_begin(scan_heat_t *s,const lp_heat_t *h,const recovery_t *g,unsigned pause_ms)
{
    *s=(scan_heat_t){0};
    /* Only the USB supply has a measured step response so far. The
     * independently observed LP heater correction also works on battery. */
    if(!h->usb || !g->active || !g->before || !g->expected_heat || h->stable<5 ||
       pause_ms<15000u || pause_ms>95000u || !h->pressure)return;
    *s=(scan_heat_t){.start=g->start,.pa=h->pressure,.prior_t=h->raw_t,.prior_h=h->raw_h,
        .usb=h->usb,.setting=(int16_t)h->setting,.active=true};
}
static inline int scan_heat_extra(scan_heat_t *s,const recovery_t *g,const climate_t *c,
    air_plan_t p,int setting,int heat,reading_t r,uint32_t now)
{
    static const uint8_t curve[]={84,76,69,63,57,52,47,43,39,35,32,29,26,24,22,20,
                                  18,16,15,13,12,11,10,8,7,5,4,3,2,2,1};
    if(!s->active)return 0;
    unsigned j=s->step;
    if(j>=8+sizeof curve)return scan_heat_stop(s,SH_DONE);
    uint32_t age=now-s->start;
    if(age>j*3000u+750u || age+750u<j*3000u)return scan_heat_stop(s,SH_RATE);
    if(!r.valid || r.temp_centi< -4000 || r.temp_centi>8500 || !r.rh_centi ||
       r.rh_centi>=10000 || r.pressure_pa<30000u || r.pressure_pa>110000u)
        return scan_heat_stop(s,SH_INPUT);
    if(!g->expected_heat || c->usb!=s->usb || setting!=s->setting || c->switched || c->ramping ||
       c->startup || !p.heater || p.temperature!=320 || p.duration!=100)
        return scan_heat_stop(s,SH_MODE);
    if(abs((int)r.pressure_pa-(int)s->pa)>18)return scan_heat_stop(s,SH_PRESSURE);
    int t=r.temp_centi,h=r.rh_centi,dt=t-s->prior_t,dh=h-s->prior_h;
    if(!j){
        if(dt<24 || dt>115 || dh> -80 || dh< -650)return scan_heat_stop(s,SH_INITIAL);
        s->t0=(int16_t)t;s->h0=(uint16_t)h;
    }else{
        int d=t-s->prev_t,e=h-s->prev_h;
        if(j<=8 && (d>2 || d< -18 || e>90 || e< -35))return scan_heat_stop(s,SH_SLOPE);
        if(j>8 && (abs(d)>8 || abs(e)>60))return scan_heat_stop(s,SH_CHANGE);
    }
    s->step=(uint8_t)(j+1);s->prev_t=(int16_t)t;s->prev_h=(uint16_t)h;
    if(j<8)return 0;
    if(j==8){
        int fall=s->t0-t;
        if(!g->heat_checked || fall<18 || fall>56 || abs(10*(s->t0-s->prior_t)-19*fall)>120 ||
           h-s->h0<40 || h-s->h0>360)return scan_heat_stop(s,SH_ENVELOPE);
        s->drop=(uint8_t)fall;
    }
    int residual=(int)(s->drop*curve[j-8]+50u)/100;
    if(residual>33)residual=33;
    if(heat+residual>1000)return scan_heat_stop(s,SH_GAIN);
    /* This approximate RH sensitivity is a veto only. BSEC computes
     * compensated RH. If the air really changes, stop correcting. */
    int humid=dh+(int)((s->prior_h*residual*6+5000)/10000);
    if(abs(dt-residual)>14 || humid< -150 || humid>110)return scan_heat_stop(s,SH_CHANGE);
    return residual;
}
