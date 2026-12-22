#pragma once
#include "monitor.h"
#include <string.h>

/* Both values fit the mandatory ATT MTU. Keep the original status layout.
 * Only a local, confirmed, unexpired session may read the companion value.
 * No history, timestamps, SSIDs, tag data or device identifiers on the wire.
 * The 8-bit revision binds both reads within one connection. */
enum { PHONE_CLIMATE=1, PHONE_IAQ=2, PHONE_TVOC=4, PHONE_STATIC=8,
       PHONE_PAUSED=16, PHONE_ADJUSTING=32, PHONE_SETTLING=64, PHONE_RAW=128 };
enum { PHONE_MAX_AGE=7500, PHONE_SCHEMA=1 };
typedef struct {
    reading_t sample;
    uint32_t serial, published, static10, ppb;
    uint16_t index10, mv;
    uint8_t revision, flags, grades, power;
    bool seen;
} phone_air_t;

static inline bool phone_recent(const phone_air_t *p,uint32_t now)
{
    return p->seen && (uint32_t)(now-p->published)<=PHONE_MAX_AGE;
}
static inline bool phone_climate(const reading_t *s)
{
    return s->valid && s->temp_centi>=-4000 && s->temp_centi<=8500 &&
           s->rh_centi<=10000u && s->pressure_pa>=30000u && s->pressure_pa<=110000u;
}
static inline bool phone_gas(const reading_t *s)
{
    return s->gas==GAS_VALID && s->gas_ohm && s->gas_ohm<=110000000u;
}
static inline bool phone_update(phone_air_t *p,const env_report_t *e,bool raw,
                                uint16_t mv,uint8_t supply,uint32_t now)
{
    /* Only accepted low-power samples have a sequence number. Explicit
     * fallback readings are stamped on receipt, never on repeated polls. */
    bool seen=e && (e->serial || raw) && (uint32_t)(now-e->published)<=PHONE_MAX_AGE;
    uint8_t power=supply&3;
    if(!raw && p->seen==seen && p->mv==mv && p->power==power &&
       (!seen || (p->serial==e->serial && p->published==e->published)))return false;
    *p=(phone_air_t){.revision=(uint8_t)(p->revision+1u),.mv=mv,.power=power,.seen=seen};
    if(!seen)return true;
    p->serial=e->serial;
    p->published=e->published;
    if(e->recovering){
        if(climate_without_gas(e) && phone_climate(&e->env)){
            p->flags=PHONE_SETTLING|PHONE_CLIMATE;p->sample=e->env;
        }else p->flags=PHONE_PAUSED;
        return true;
    }
    if(raw)p->flags=PHONE_RAW;
    if(e->adjusting)p->flags|=PHONE_ADJUSTING;
    if(e->post_scan || e->thermal_tail)p->flags|=PHONE_SETTLING;
    if(e->climate==CLIMATE_OK && phone_climate(&e->env)){
        p->sample=e->env;
        p->flags|=PHONE_CLIMATE;
    }
    if(raw || !e->env.valid || !phone_gas(&e->env) || !iaq_ready(&e->q) || display_iaq(e)>5000u)return true;
    p->index10=(uint16_t)display_iaq(e);
    p->grades=e->q.accuracy;
    p->flags|=PHONE_IAQ;
    if(tvoc_ready(&e->q) && display_tvoc(e)<=10000000u){
        p->ppb=display_tvoc(e);
        p->grades|=e->q.tvoc_accuracy<<2;
        p->flags|=PHONE_TVOC;
    }
    if(static_iaq_ready(&e->q) && e->q.static10<=10000000u){
        p->static10=e->q.static10;
        p->grades|=e->q.static_accuracy<<4;
        p->flags|=PHONE_STATIC;
    }
    return true;
}
static inline void phone_put16(uint8_t *d,uint16_t v){d[0]=(uint8_t)v;d[1]=(uint8_t)(v>>8);}
static inline void phone_put32(uint8_t *d,uint32_t v)
{
    phone_put16(d,(uint16_t)v);
    phone_put16(d+2,(uint16_t)(v>>16));
}
static inline void phone_status(const phone_air_t *p,bool linked,uint32_t now,uint8_t *out)
{
    /* Preserve phase, IP state, submission bit and protocol error byte. */
    out[3]&=4u;
    memset(out+4,0,14);
    out[19]=0;
    if(!linked)return;
    out[19]=p->revision;
    phone_put16(out+16,p->mv);
    if(!phone_recent(p,now) || !(p->flags&PHONE_CLIMATE))return;
    out[3]|=1;
    phone_put16(out+4,(uint16_t)p->sample.temp_centi);
    phone_put16(out+6,(uint16_t)p->sample.rh_centi);
    phone_put32(out+8,p->sample.pressure_pa);
    if(phone_gas(&p->sample)){
        out[3]|=2;
        phone_put32(out+12,p->sample.gas_ohm);
    }
}
static inline unsigned phone_detail(const phone_air_t *p,bool linked,uint32_t now,uint8_t *out)
{
    memset(out,0,20);
    if(!linked)return 0;
    out[0]=PHONE_SCHEMA;
    out[1]=p->revision;
    out[16]=p->power;
    if(!phone_recent(p,now)){
        phone_put16(out+4,UINT16_MAX);
        return 20;
    }
    out[2]=p->flags;
    out[3]=p->grades;
    phone_put16(out+4,(uint16_t)(now-p->published));
    phone_put16(out+6,p->index10);
    phone_put32(out+8,p->static10);
    phone_put32(out+12,p->ppb);
    return 20;
}
