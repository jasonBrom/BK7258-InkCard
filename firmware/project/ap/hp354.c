#include "hp354.h"
#include "badge_core.h"
#include <stdio.h>
#include <string.h>

/* Bosch HP-354 temperature/time pairs; the driver expects counts, not ms,
 * in its parallel-mode gas_wait registers. */
uint16_t hp_temperature[HP_POINTS]={320,100,100,100,200,200,200,320,320,320};
uint16_t hp_multiplier[HP_POINTS]={5,2,10,30,5,5,5,5,5,5};
static void put16(uint8_t *b,uint16_t x){b[0]=(uint8_t)x;b[1]=(uint8_t)(x>>8);}
static void put32(uint8_t *b,uint32_t x){put16(b,x);put16(b+2,x>>16);}

bool hp_start(hp_run_t *r,uint32_t board,uint32_t sensor,uint32_t session,uint8_t tag)
{
    memset(r,0,sizeof *r);
    if(!board || !sensor || !session || tag>3)return false;
    r->feed=(hp_wire_t){.status=HP_ACTIVE,.sensor=sensor,.board=board,.session=session,.tag=tag};
    return true;
}
static void seal(hp_run_t *r)
{
    hp_wire_t *f=&r->feed;
    f->completed=r->cycle;
    f->saved=false;
    for(unsigned i=0;i<HP_POINTS;i++){
        hp_sample_t *p=&r->p[i];
        uint8_t *b=f->rows[i];
        put16(b,r->cycle);put32(b+2,p->ms);
        put16(b+6,(uint16_t)p->temp);put16(b+8,p->rh);
        put32(b+10,p->pa);put32(b+13,p->ohms);
        b[17]=p->step;b[18]=p->meas;b[19]=r->current_tag;
    }
    f->crc=badge_crc32(f->rows,sizeof f->rows);
    r->accepted++;
}
bool hp_accept(hp_run_t *r,hp_sample_t p)
{
    if(r->feed.status!=HP_ACTIVE)return false;
    /* A parallel heater dwell contains multiple ~140 ms T/P/H fields.
     * Only its last field has gas_valid. Intermediate fields may carry
     * the previous raw gas bytes and are never a new heater endpoint. */
    if((p.flags&0xa0u)!=0xa0u)return false;
    if(p.step==0){
        if(r->filled){r->dropped++;r->reasons[HP_MISSING]++;}
        if(r->cycle==UINT16_MAX){r->feed.status=HP_LIMIT;return false;}
        r->filled=0;r->cycle++;
        /* Label changes take effect only on the next complete cycle. */
        r->current_tag=r->feed.tag;
    }else if(!r->filled)return false;
    unsigned cause=HP_REASONS;
    if(p.step!=r->filled || p.step>=HP_POINTS)cause=HP_MISSING;
    else if(!(p.flags&0x10u))cause=HP_UNSTABLE;
    else if(p.adc==0 || p.adc>=1023)cause=HP_ADC_EDGE;
    else if(!p.valid || !hp_gas_endpoint(p))cause=HP_PHYSICS;
    else if(r->filled && !hp_adjacent(r,p))cause=HP_TIMING;
    if(cause!=HP_REASONS){
        r->dropped++;r->reasons[cause]++;r->filled=0;return false;
    }
    r->p[r->filled++]=p;
    r->last_ms=p.ms;r->meas=p.meas;
    if(r->filled!=HP_POINTS)return false;
    r->filled=0;
    seal(r);
    return true;
}

bool hp_read(const hp_wire_t *f,unsigned part,uint8_t b[20])
{
    if(!part){
        b[0]=f->status;b[1]=(f->saved?0x80u:0u)|f->tag;put16(b+2,f->completed);
        put32(b+4,f->sensor);put32(b+8,f->session);put32(b+12,f->board);put32(b+16,f->crc);
        return true;
    }
    if(part>HP_POINTS || !f->completed)return false;
    memcpy(b,f->rows[part-1],20);
    return true;
}
int hp_csv(const hp_run_t *r,unsigned i,char line[HP_LINE])
{
    if(i>=HP_POINTS || !r->feed.completed || r->filled || r->feed.completed!=r->cycle)return 0;
    const hp_wire_t *f=&r->feed;
    const hp_sample_t *p=&r->p[i];
    int n=snprintf(line,HP_LINE,"%lu,%lu,%lu,%u,%u,%u,%lu,%d,%u,%lu,%lu,%u,%lu",
        (unsigned long)f->board,(unsigned long)f->sensor,(unsigned long)f->session,f->completed,
        p->step,p->meas,(unsigned long)p->ms,(int)p->temp,p->rh,(unsigned long)p->pa,
        (unsigned long)p->ohms,r->current_tag,(unsigned long)f->crc);
    return n>0 && n<HP_LINE-2?n:0;
}
