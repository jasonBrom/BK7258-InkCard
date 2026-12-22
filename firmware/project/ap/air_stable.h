#pragma once
#include "monitor.h"
/* Application policy, distinct from Bosch's IAQ. A high-power sweep leaves
 * a pronounced positive resistance transient, even after the no-heat interval.
 * Recondition with real LP cycles; never feed made-up observations to BSEC. */
typedef struct {
    uint32_t start, last, before, r[6];
    unsigned samples, quiet, returned;
    bool active, climate_open, pcb_correcting;
    uint8_t climate_pairs, expected_heat, omitted_heat;
    bool heat_checked;
    int prev_t, prev_h;
} recovery_t;

/* The BSEC LP temperature output normally reflects the preceding heater
 * cycle. After a gas-less step, 3.3.0.1 can omit that component even though
 * the physical LP heater continued running. Observe its contribution in
 * fresh LP frames. Never hardcode a room, board or charger offset. */
typedef struct {
    uint32_t last;
    int setting;
    unsigned count,delta;
    bool usb;
    uint8_t stable;
    int16_t raw_t;
    uint16_t raw_h;
    uint32_t pressure;
} lp_heat_t;
static inline void lp_heat_observe(lp_heat_t *h,const climate_t *c,reading_t r,
    const air_result_t *a,air_plan_t p,int setting,uint32_t now)
{
    int d=(int)r.temp_centi-a->temp_centi-setting;
    if(!iaq_ready(a) || !a->temp_ok || !a->hum_ok || !r.valid || r.gas!=GAS_VALID ||
        !climate_consistent(r,a) || c->startup || c->switched || c->ramping ||
        p.duration!=100 || p.temperature!=320 || !p.heater || d<4 || d>35){
        *h=(lp_heat_t){0};return;
    }
    if(h->setting!=setting || h->usb!=c->usb || (uint32_t)(now-h->last)>3500u ||
        abs((int)h->delta-d)>1)h->count=0;
    if(!h->count || abs((int)r.temp_centi-h->raw_t)>6 || abs((int)r.rh_centi-h->raw_h)>35 ||
       abs((int)r.pressure_pa-(int)h->pressure)>10)h->stable=0;
    if(h->stable<5)h->stable++;
    h->raw_t=r.temp_centi;h->raw_h=r.rh_centi;h->pressure=r.pressure_pa;
    h->setting=setting;h->usb=c->usb;h->last=now;h->delta=(unsigned)d;
    if(h->count<5)h->count++;
}
static inline unsigned lp_heat_before(const lp_heat_t *h,uint32_t pause)
{
    return h->count>=5 && (uint32_t)(pause-h->last)<=4500u?h->delta:0;
}
static inline int lp_heat_input(recovery_t *g,const lp_heat_t *h,const climate_t *c,
    air_plan_t p,int setting)
{
    if(!g->expected_heat || h->usb!=c->usb || c->switched || c->ramping ||
       setting!=h->setting || setting+g->expected_heat>1000 || !p.heater ||
       p.duration!=100 || p.temperature!=320){
        g->expected_heat=g->omitted_heat=0;return setting;
    }
    return setting+g->omitted_heat;
}
static inline void lp_heat_check(recovery_t *g,reading_t r,const air_result_t *q,int input)
{
    if(!g->expected_heat || !r.valid || !q->temp_ok || !q->hum_ok || q->error)return;
    int residual=(int)r.temp_centi-q->temp_centi-input;
    if(!g->heat_checked){
        /* An unmodified T/H-only LP pair is the control. Add heat only
         * when that pair demonstrably lacks the learned contribution. */
        g->heat_checked=true;
        if(abs(residual)<=1)g->omitted_heat=g->expected_heat;
    }
    if(abs(residual+g->omitted_heat-g->expected_heat)>2)
        g->omitted_heat=g->expected_heat=0;
}
static inline uint32_t air_med3(uint32_t a,uint32_t b,uint32_t c)
{
    if(a>b){uint32_t t=a;a=b;b=t;}
    return b<c?b:a>c?a:c;
}
static inline bool air_recovering(recovery_t *g,uint32_t t,reading_t r)
{
    if(!g->active)return false;
    uint32_t age=t-g->start;
    bool limit=age>=75000u;
    if(age>=105000u || (limit && !g->before)){g->active=false;return false;}
    if(!r.valid || r.gas!=GAS_VALID || !r.gas_ohm || r.gas_ohm>110000000u){
        g->samples=g->quiet=g->returned=0;g->active=!limit;return g->active;
    }
    if(g->samples && (uint32_t)(t-g->last)>4500u)g->samples=g->quiet=g->returned=0;
    g->last=t;
    for(int i=0;i<5;i++)g->r[i]=g->r[i+1];
    g->r[5]=r.gas_ohm;
    if(++g->samples<6){g->active=!limit;return g->active;}
    uint32_t a=air_med3(g->r[0],g->r[1],g->r[2]);
    uint32_t b=air_med3(g->r[3],g->r[4],g->r[5]);
    uint32_t d=a>b?a-b:b-a;
    /* Two windows with <0.9% drift over 9 s. A sustained drop >10%
     * below the pre-scan resistance can be a real event, admit it early. */
    if((uint64_t)d*1000u<=(uint64_t)a*9u)g->quiet++;
    else g->quiet=0;
    /* In a quiet room the positive resistance tail often continues to
     * fall after the old gate. Extend it only for that signature. Two
     * near-flat windows, a rebound, a much larger change or an actual
     * drop should not be hidden. These are product limits, not BSEC. */
    if(b>=a || (uint64_t)d*1000u<=(uint64_t)a*4u)g->returned++;
    else g->returned=0;
    bool returning=g->before && (uint64_t)b*100u>(uint64_t)g->before*102u &&
        (uint64_t)b*100u<(uint64_t)g->before*120u && g->returned<2 && b<=a;
    if(((limit || (age>=24000u && g->quiet>=2)) && !returning) ||
       (g->before && (uint64_t)b*10u<(uint64_t)g->before*9u && r.gas_ohm<g->before))
        g->active=false;
    return g->active;
}

/* An HP scan cannot measure ambient climate. On returning to actual LP
 * samples, accept compensated pairs independently of the gas tail. Reject
 * warm, dry self-heating and sudden power or pressure transitions. No
 * replacement temperature, RH extrapolation or forced "clean" baseline. */
static inline bool air_climate_open(recovery_t *g,const climate_t *c,reading_t r,
                                    const air_result_t *q,uint32_t now)
{
    if(!g->before || (!c->count && !g->climate_open) || c->startup || c->ramping || c->switched ||
       !climate_consistent(r,q) || !c->last_pa ||
       abs((int)r.pressure_pa+c->trim.value[TRIM_PA]-(int)c->last_pa)>18 ||
       (uint32_t)(now-c->last)>240000u){
        g->climate_pairs=0;g->climate_open=false;return false;
    }
    if(g->climate_open)return true;
    int t=q->temp_centi,h=(int)q->hum_centi+c->trim.value[TRIM_RH];
    if((uint32_t)(now-g->start)<(g->pcb_correcting?33000u:42000u) || abs(t-c->temp)>10 || abs(h-c->rh)>70)
        g->climate_pairs=0;
    else if(g->climate_pairs && abs(t-g->prev_t)<=4 && abs(h-g->prev_h)<=25)
        g->climate_pairs++;
    else g->climate_pairs=1;
    g->prev_t=t;g->prev_h=h;
    g->climate_open=g->climate_pairs>=3;
    return g->climate_open;
}

typedef struct {
    uint32_t last, samples, last_tvoc, tv_samples;
    uint32_t values[3], tv[3], filtered, iq8, ppb;
    uint32_t prior_ohm, resume_time, anchor_ohm, anchor_iaq, early_ohm, gas[3];
    int prior_temp, prior_rh, anchor_temp, anchor_rh;
    bool ease, flat, mature;
} air_filter_t;

/* Display policy only. A 3 s LP cycle can be interrupted for an HP
 * reference. Following that confirmed switch, Rgas often drifts back down
 * from a small overshoot even after the recovery gate. During that period
 * use a lower gain only on improvements. Never adjust Bosch outputs, learn
 * a synthetic baseline, or delay a worsening median. No generic gap,
 * continuous LP monitoring or unqualified sample starts this rule. */
static inline bool air_similar(int dt,int dh)
{
    return dt>=-90 && dt<=90 && dh>=-270 && dh<=270;
}
/* All IAQ distances use tenths. A single release threshold made two
 * almost identical improvements produce visibly different second steps.
 * Gradually restore ordinary gain from 35 to 55 points. */
enum { AIR_EASE_LOW=350u, AIR_EASE_HIGH=550u, AIR_EASE_WIDTH=AIR_EASE_HIGH-AIR_EASE_LOW };
static inline unsigned air_gain(air_filter_t *f,const env_report_t *e,uint32_t med)
{
    if(!f->ease)return 64;
    unsigned age=(uint32_t)(e->q.time-f->resume_time);
    uint32_t r=e->env.gas_ohm;
    if(age>=93000u || !e->q.hum_ok || !e->q.temp_ok || !e->env.valid ||
       e->env.gas!=GAS_VALID || !air_similar(e->q.temp_centi-f->anchor_temp,
       (int)e->q.hum_centi-f->anchor_rh) || med>f->filtered ||
       (age>=6000u && med+AIR_EASE_HIGH<=f->anchor_iaq) ||
       (uint64_t)r*200u<(uint64_t)f->anchor_ohm*199u ||
       (uint64_t)r*100u>=(uint64_t)f->anchor_ohm*111u){
        f->ease=false;
        return 64;
    }
    f->gas[(f->samples-1u)%3u]=r;
    if(!age)f->gas[1]=f->gas[2]=r;
    uint32_t recent=air_med3(f->gas[0],f->gas[1],f->gas[2]);
    /* Already waited more than the original 75 s LP gate. For small
     * residuals, once the rolling median has
     * returned within 1% of the prior gas value there is no reason for
     * a second long display hold. Keep the regular LP median and gain. */
    if(f->mature && age>=12000u && med+100u>=f->anchor_iaq &&
       (uint64_t)recent*100u<=(uint64_t)f->anchor_ohm*101u){
        f->ease=false;return 64;
    }
    if(age<=8000u)f->early_ohm=recent;
    /* If resistance does not exhibit a return, release earlier. This
     * also bounds lag when ventilation actually changed during a scan. */
    if(age>=24000u && age<=36000u && (uint64_t)recent*1000u >= (uint64_t)f->early_ohm*996u)
        f->flat=true;
    unsigned start=f->flat?24000u:45000u,span=f->flat?24000u:48000u;
    if(age>=start+span){f->ease=false;return 64;}
    unsigned u=age>start?(age-start)*256u/span:0;
    if(age>=6000u && f->anchor_iaq>med+AIR_EASE_LOW){
        unsigned phase=(f->anchor_iaq-med-AIR_EASE_LOW)*256u/AIR_EASE_WIDTH;
        if(phase>u)u=phase;
    }
    return 1u+(23u*u*u+32768u)/65536u;
}
/* Largest delta is 10M ppb, gain <= 40/64. Round sub-LSB changes
 * towards the target to avoid a permanent residual. No overshoot. */
static inline uint32_t air_track(uint32_t x,uint32_t y,unsigned normal,
                                  unsigned gain,uint32_t margin)
{
    bool down=y<x;
    uint32_t d=down?x-y:y-x;
    uint32_t step=d*normal;
    if(down && gain<normal){
        step=d*gain;
        /* Only a bounded part of the residual gets the slower response.
         * The rest advances at the ordinary gain even on the first step. */
        if(d>margin && step<(d-margin)*normal)step=(d-margin)*normal;
    }
    step=(step+63u)/64u;
    return down?x-step:x+step;
}
/* Q8 internal IAQ, tenths on the wire. The median rejects a single bad
 * frame. Unavailable LP results never enter the ring. */
static inline void air_filter(air_filter_t *f,env_report_t *e)
{
    e->filtered=e->post_scan=false;
    if(!iaq_ready(&e->q))return;
    uint32_t now=e->q.time;
    unsigned life=e->resumed_reference?240000u:210000u;
    if(f->samples && (uint32_t)(now-f->last)>life)*f=(air_filter_t){0};
    if(f->samples && (uint32_t)(now-f->last)>5500u){
        f->ease=e->resumed_reference && f->prior_ohm && e->q.temp_ok && e->q.hum_ok &&
            air_similar(e->q.temp_centi-f->prior_temp,(int)e->q.hum_centi-f->prior_rh) &&
            (uint64_t)e->env.gas_ohm*100u>(uint64_t)f->prior_ohm*101u &&
            (uint64_t)e->env.gas_ohm*100u<(uint64_t)f->prior_ohm*110u;
        f->anchor_ohm=f->prior_ohm;f->anchor_iaq=f->filtered;
        f->anchor_temp=f->prior_temp;f->anchor_rh=f->prior_rh;
        f->resume_time=now;f->flat=false;f->mature=e->mature_return;
        f->values[0]=f->values[1]=f->values[2]=f->filtered;
        f->samples=3;
    }
    f->prior_ohm=(e->q.temp_ok && e->q.hum_ok && e->env.valid &&
                  e->env.gas==GAS_VALID)?e->env.gas_ohm:0;
    f->prior_temp=e->q.temp_centi;f->prior_rh=e->q.hum_centi;
    f->last=now;
    uint32_t x=e->q.iaq10;
    f->values[f->samples++%3]=x;
    unsigned gain=64u;
    if(f->samples==1){f->filtered=x;f->iq8=x*256u;}
    if(f->samples>=3){
        uint32_t med=air_med3(f->values[0],f->values[1],f->values[2]);
        uint32_t d=med>f->filtered?med-f->filtered:f->filtered-med;
        unsigned w=d>=250?40:d>=80?24:d>=25?16:8;
        if(med<f->filtered && w>24)w=24;
        gain=air_gain(f,e,med);
        /* Limit the fast component of a moderate improvement as well.
         * The upper bound disappears progressively for large changes.
         * Worsening and uninterrupted LP use the ordinary path above. */
        if(med<f->filtered && f->ease && w>16 && d<AIR_EASE_HIGH){
            unsigned rem=d>AIR_EASE_LOW?(d-AIR_EASE_LOW)*256u/AIR_EASE_WIDTH:0;
            w=16u+((w-16u)*rem+128u)/256u;
            if(gain>w)w=gain;
        }
        f->iq8=air_track(f->iq8,med*256u,w,gain,180u*256u);
        f->filtered=(f->iq8+128u)/256u;
    }
    e->filtered=true;
    e->post_scan=f->ease;
    e->index10=(uint16_t)f->filtered;
    if(!tvoc_ready(&e->q))return;
    if(f->tv_samples && (uint32_t)(now-f->last_tvoc)>life)f->tv_samples=0;
    if(f->tv_samples && (uint32_t)(now-f->last_tvoc)>5500u){
        f->tv[0]=f->tv[1]=f->tv[2]=f->ppb;f->tv_samples=3;
    }
    f->last_tvoc=now;
    f->tv[f->tv_samples++%3]=e->q.tvoc_ppb;
    if(f->tv_samples==1)f->ppb=e->q.tvoc_ppb;
    if(f->tv_samples>=3){
        uint32_t p=air_med3(f->tv[0],f->tv[1],f->tv[2]);
        uint32_t margin=f->ppb/5u;
        f->ppb=air_track(f->ppb,p,20u,gain,margin>256u?256u:margin);
    }
    e->ppb=f->ppb;
}
