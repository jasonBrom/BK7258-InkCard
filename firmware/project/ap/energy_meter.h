#pragma once
#include "energy.h"

/* One battery interval, kept only in RAM. Accumulate unsigned deltas between
 * foreground samples so a tick wrap is harmless. Nothing here wakes the CPU,
 * touches the ADC or writes flash. The presentation buckets are disjoint.
 * Wi-Fi demand, panel drive and sleep permission overlap those buckets. */
enum { E_OTHER=5, E_READING=6, E_BUCKETS=7 };
typedef struct {
    uint64_t ms[E_BUCKETS],wifi,drive,permitted;
    uint32_t activations;
} energy_period_t;
typedef struct {
    energy_period_t current,last;
    uint64_t drive,permitted;
    uint32_t stamp,activations;
    uint8_t bucket;
    bool wifi,active,have_last;
} energy_meter_t;

static inline void energy_measure(energy_meter_t *m,uint32_t now,bool usb,bool wifi,
    bool paper,bool dashboard,unsigned rate,uint32_t activations,uint64_t drive,uint64_t permitted)
{
    if(m->active){
        uint32_t delta=now-m->stamp;
        m->current.ms[m->bucket]+=delta;
        if(m->wifi)m->current.wifi+=delta;
        m->current.activations+=activations-m->activations;
        m->current.drive+=drive-m->drive;
        m->current.permitted+=permitted-m->permitted;
        if(usb){
            uint64_t total=0;
            for(unsigned i=0;i<E_BUCKETS;i++)total+=m->current.ms[i];
            /* Reconnecting a loose USB cable can produce a short bounce.
             * Never replace a useful record with a sub-two-second period. */
            if(total>=2000u){
                m->last=m->current;
                m->have_last=true;
            }
            m->active=false;
        }
    }
    if(usb)return;
    if(!m->active)m->current=(energy_period_t){0};
    m->active=true;
    m->stamp=now;
    m->bucket=paper?E_READING:dashboard && rate<E_OTHER?rate:E_OTHER;
    m->wifi=wifi;
    m->activations=activations;
    m->drive=drive;
    m->permitted=permitted;
}
