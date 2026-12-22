#pragma once
#include "air.h"
/* LP mode only. Track the *change* in Bosch's compensated gas signal.
 * Measurements are not chemical identities or calibrated concentrations.
 * Five consecutive 3 s samples form one robust block. All thresholds in this
 * file are application choices. They are independent of the BSEC IAQ value. */
enum { ODOR_WAIT, ODOR_LEARN, ODOR_BACKGROUND, ODOR_TRANSIENT, ODOR_DROP,
       ODOR_UP, ODOR_CLIMATE, ODOR_RECOVER, ODOR_STATES };
enum { ODOR_WINDOW=5, ODOR_WARMUP=40, ODOR_HOLD=8 };
typedef struct {
    int16_t delta, limit, reference;
    uint8_t state, learning;
    uint32_t events, duration_s;
} odor_view_t;
typedef struct {
    int16_t block[ODOR_WINDOW];
    int32_t ref_q8, noise_q8, hum_q4, temp_q4;
    uint32_t last, began;
    unsigned filled, warm, hold, agree, release, recovery;
    int direction, active;
    bool started;
    odor_view_t view;
} odor_watch_t;
static inline int odor_abs(int n){return n<0?-n:n;}
static inline int odor_limit(int n,int lo,int hi){return n<lo?lo:(n>hi?hi:n);}
static inline int odor_median(const int16_t *x)
{
    int16_t v[ODOR_WINDOW];
    for(int i=0;i<ODOR_WINDOW;i++){
        int j=i;
        while(j && v[j-1]>x[i]){v[j]=v[j-1];--j;}
        v[j]=x[i];
    }
    return v[ODOR_WINDOW/2];
}
static inline void odor_reset(odor_watch_t *w)
{
    uint32_t events=w->view.events;
    *w=(odor_watch_t){0};
    w->view.events=events;
}
static inline odor_view_t odor_feed(odor_watch_t *w,const air_result_t *q)
{
    uint32_t dt=q->time-w->last;
    if(w->started && dt>90000u)odor_reset(w);
    if(!q->valid || !q->comp_ok || !q->stabilized || !q->hum_ok || !q->temp_ok ||
        q->gas_log<1000 || q->gas_log>=12000 || q->hum_centi>10000 ||
        q->temp_centi< -4500 || q->temp_centi>8500){
        w->filled=w->agree=w->release=0;
        odor_view_t missing={.state=ODOR_WAIT,.events=w->view.events};
        return missing;
    }
    if(w->started && dt<1500u)return w->view;
    if(w->started && dt>5000u)w->filled=w->agree=w->release=0;
    w->started=true;
    w->last=q->time;
    w->block[w->filled++]=q->gas_log;
    if(!w->warm)w->view.state=ODOR_LEARN;
    if(w->filled<ODOR_WINDOW)return w->view;
    w->filled=0;
    int x=odor_median(w->block);
    int h=q->hum_centi*16, t=q->temp_centi*16;
    if(!w->warm){
        w->ref_q8=x*256;w->hum_q4=h;w->temp_q4=t;
        w->noise_q8=8*256;
    }
    int ref=(w->ref_q8+128)/256, delta=x-ref;
    int lim=odor_limit((w->noise_q8*6+128)/256,60,160);
    bool climate=odor_abs(w->hum_q4-h)>300*16 || odor_abs(w->temp_q4-t)>100*16;
    w->hum_q4+=(h-w->hum_q4)/6;
    w->temp_q4+=(t-w->temp_q4)/6;
    w->view.reference=(int16_t)ref;
    w->view.limit=(int16_t)lim;
    w->view.delta=(int16_t)delta;
    w->view.duration_s=0;
    if(w->warm<ODOR_WARMUP){
        ++w->warm;
        w->ref_q8+=(x*256-w->ref_q8)/(w->warm<8?2:6);
        w->noise_q8+=(odor_limit(odor_abs(delta),1,30)*256-w->noise_q8)/8;
        w->view.learning=(uint8_t)(100*w->warm/ODOR_WARMUP);
        w->view.state=ODOR_LEARN;
        return w->view;
    }
    if(climate)w->hold=ODOR_HOLD;
    if(w->hold){
        w->hold--;
        w->active=w->direction=0;w->agree=w->release=w->recovery=0;
        w->view.state=ODOR_CLIMATE;
        return w->view;
    }
    int sign=delta>0?1:-1;
    if(w->active){
        if(delta*w->active<lim/2)++w->release;else w->release=0;
        if(w->release>=3){
            w->active=0;w->release=w->agree=0;w->recovery=4;
        }else{
            w->view.state=w->active<0?ODOR_DROP:ODOR_UP;
            w->view.duration_s=(q->time-w->began)/1000u;
            return w->view; /* Do not train the reference on an event. */
        }
    }
    if(odor_abs(delta)>=lim){
        w->agree=sign==w->direction?w->agree+1:1;
        w->direction=sign;
        if(w->agree>=2){
            w->active=sign;
            w->began=q->time;w->view.events++;
            w->view.state=sign<0?ODOR_DROP:ODOR_UP;
        }else w->view.state=ODOR_TRANSIENT;
    }else{
        w->agree=0;w->direction=0;
        w->view.state=w->recovery?ODOR_RECOVER:ODOR_BACKGROUND;
        if(w->recovery)w->recovery--;
        /* Bounded exponential tracking. Smaller increments near outliers. */
        w->ref_q8+=odor_limit(x*256-w->ref_q8,-25*256,25*256)/64;
        int dev=odor_limit(odor_abs(delta),1,24);
        w->noise_q8+=(dev*256-w->noise_q8)/32;
    }
    return w->view;
}
