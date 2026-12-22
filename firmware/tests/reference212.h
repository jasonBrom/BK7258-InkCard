#pragma once
/* Test-only exact 2.1.2 display policy from project/ap/air_stable.h
 * SHA-256 286e71e4abc1bd6ebacfaa4571d7b75a5b7f8d287880b76744059e355ec00f9b.
 * Shares air_med3. Symbols renamed for side-by-side replay. */
typedef struct {
    uint32_t last, samples, last_tvoc, tv_samples;
    uint32_t values[3], tv[3], filtered, ppb;
    uint32_t prior_ohm, resume_time;
    int prior_temp, prior_rh;
    bool ease;
} ref212_filter_t;
static inline uint32_t ref212_blend(uint32_t prior,uint32_t next,unsigned weight)
{
    return (prior*(16u-weight)+next*weight+8u)/16u;
}
/* Run at sensor cadence even off-page. Median kills isolated spikes.
 * Fixed-point IIR is gentle on jitter and fast for sustained steps.
 * Keep raw, qualified q for CSV, USB and diagnostics. */
static inline void ref212_filter(ref212_filter_t *f,env_report_t *e)
{
    if(!iaq_ready(&e->q))return;
    uint32_t now=e->q.time;
    if(f->samples && (uint32_t)(now-f->last)>210000u)*f=(ref212_filter_t){0};
    /* A brief resistance overshoot after switching back from the HP
     * program can resemble a sudden improvement. Ease only decreases
     * for at most 45 s in an otherwise similar climate. Never slow a
     * worsening reading or reuse this rule after a general outage. */
    int dt=e->q.temp_centi-f->prior_temp;
    int dh=(int)e->q.hum_centi-f->prior_rh;
    if(f->samples && (uint32_t)(now-f->last)>5500u){
        f->ease=e->resumed_reference && f->prior_ohm && e->q.temp_ok && e->q.hum_ok &&
            dt>=-100 && dt<=100 && dh>=-300 && dh<=300 &&
            (uint64_t)e->env.gas_ohm*100u>(uint64_t)f->prior_ohm*101u &&
            (uint64_t)e->env.gas_ohm*100u<(uint64_t)f->prior_ohm*115u;
        f->resume_time=now;
        f->values[0]=f->values[1]=f->values[2]=f->filtered;
        f->samples=3;
    }
    unsigned since=now-f->resume_time;
    if(since>=45000u || dt< -100 || dt>100 || dh< -300 || dh>300 ||
       !e->q.hum_ok || !e->q.temp_ok)f->ease=false;
    f->prior_ohm=(e->q.temp_ok && e->q.hum_ok)?e->env.gas_ohm:0;
    f->prior_temp=e->q.temp_centi;f->prior_rh=e->q.hum_centi;
    f->last=now;
    uint32_t x=e->q.iaq10;
    f->values[f->samples++%3]=x;
    if(f->samples==1)f->filtered=x;
    if(f->samples>=3){
        uint32_t med=air_med3(f->values[0],f->values[1],f->values[2]);
        uint32_t d=med>f->filtered?med-f->filtered:f->filtered-med;
        unsigned w=d>=250?10:d>=80?6:d>=25?4:2;
        if(med<f->filtered && w>6)w=6;
        if(med>f->filtered)f->ease=false;
        unsigned recovery_weight=1u+since/9000u;
        if(f->ease && med<f->filtered && w>recovery_weight)w=recovery_weight;
        f->filtered=ref212_blend(f->filtered,med,w);
    }
    e->filtered=true;
    e->index10=(uint16_t)f->filtered;
    if(!tvoc_ready(&e->q))return;
    if(f->tv_samples && (uint32_t)(now-f->last_tvoc)>210000u)f->tv_samples=0;
    if(f->tv_samples && (uint32_t)(now-f->last_tvoc)>5500u){
        f->tv[0]=f->tv[1]=f->tv[2]=f->ppb;f->tv_samples=3;
    }
    f->last_tvoc=now;
    f->tv[f->tv_samples++%3]=e->q.tvoc_ppb;
    if(f->tv_samples==1)f->ppb=e->q.tvoc_ppb;
    if(f->tv_samples>=3)f->ppb=ref212_blend(f->ppb,air_med3(f->tv[0],f->tv[1],f->tv[2]),5);
    e->ppb=f->ppb;
}
