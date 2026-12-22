#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

enum {MIC_IDLE,MIC_BASE,MIC_SPEAK,MIC_DONE,MIC_CANCEL,MIC_ERROR};
typedef struct {
    unsigned phase, floor, peak, strong, count, clipped, sum;
    uint32_t start;
} mic_meter_t;
static inline bool mic_active(const mic_meter_t *m)
{ return m->phase==MIC_BASE || m->phase==MIC_SPEAK; }

/* One 20 ms mono PCM frame. Only scalar statistics survive. */
static inline void mic_frame(mic_meter_t *m,const int16_t *audio,unsigned n)
{
    if(!n || !mic_active(m))return;
    int32_t sum=0;
    for(unsigned i=0;i<n;i++)sum+=audio[i];
    int mean=sum/(int)n;
    uint64_t energy=0;
    for(unsigned i=0;i<n;i++){
        int a=audio[i], v=a-mean;
        energy+=(int64_t)v*v;
        if(m->phase==MIC_SPEAK && (a>=32760 || a<=-32760))m->clipped++;
    }
    energy/=n;
    unsigned lo=0,hi=65536;
    while(hi>lo+1){
        unsigned mid=(lo+hi)/2;
        if((uint64_t)mid*mid>energy)hi=mid;else lo=mid;
    }
    if(m->phase==MIC_BASE)m->sum+=lo;
    else {
        if(lo>m->peak)m->peak=lo;
        if(lo>m->floor*3 && lo>=12)m->strong++;
    }
    m->count++;
}
static inline unsigned mic_phase_end(mic_meter_t *m)
{
    if(m->phase==MIC_BASE && m->count>=80){
        m->floor=m->sum/m->count;
        m->count=0;
        return MIC_SPEAK;
    }
    return m->phase==MIC_SPEAK && m->count>=240 ? MIC_DONE : MIC_ERROR;
}
void mic_poll(mic_meter_t *meter,bool request,bool visible);
