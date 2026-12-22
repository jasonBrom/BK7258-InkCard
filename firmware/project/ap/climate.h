#pragma once
#include "air.h"
#include <math.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>

/* UI signs are additive: reference minus indicated. Temperature is applied
 * once, as negative BSEC_INPUT_HEATSOURCE. The RH term is a residual after
 * temperature compensation, not another psychrometric correction. */
enum { TRIM_USB, TRIM_BAT, TRIM_RH, TRIM_PA, TRIM_COUNT };
/* 3.0.5: LP is continuous by default. Only an explicit save of the
 * alternating schedule in this schema allows automatic HP scans. */
typedef struct {int16_t value[TRIM_COUNT];uint32_t air_only;} air_trim_t;
static inline int trim_limit(unsigned i)
{
    return i==TRIM_RH?2000:i==TRIM_PA?1500:1000;
}
static inline bool trim_ok(const air_trim_t *s)
{
    if(s->air_only>1u)return false;
    for(unsigned i=0;i<TRIM_COUNT;i++)
        if(s->value[i]<-trim_limit(i) || s->value[i]>trim_limit(i))return false;
    return true;
}
typedef struct {
    uint32_t magic,sensor,revision;
    air_trim_t values;
    uint32_t crc;
} air_trim_blob_t;
#define INK_TRIM_LEGACY 0x314d5254u
#define INK_TRIM_MAGIC 0x324d5254u
static inline bool trim_matches(const air_trim_blob_t *p,uint32_t chip)
{
    return chip && p->sensor==chip && (p->magic==INK_TRIM_MAGIC || p->magic==INK_TRIM_LEGACY) && trim_ok(&p->values) &&
        p->crc==badge_crc32(p,offsetof(air_trim_blob_t,crc));
}
typedef struct {
    air_trim_t trim;
    bool usb,ramping,configured;
    int from;
    uint32_t since,last;
    int t[3],h[3],temp,rh;
    unsigned count;
    uint32_t tail_begin;
    int16_t edge_temp,edge_rh;
    bool check_tail,tail,switched;
    uint32_t last_pa;
    uint32_t first_valid;
    bool startup,start_seen;
    uint8_t quiet_pairs;
} climate_t;
static inline int climate_heat(climate_t *s,bool usb,uint32_t now)
{
    int target=-s->trim.value[usb?TRIM_USB:TRIM_BAT];
    if(!s->configured){
        s->configured=true;s->usb=usb;s->from=target;
    }
    int prior=-s->trim.value[s->usb?TRIM_USB:TRIM_BAT];
    uint32_t age=now-s->since;
    if(age>=120000u)s->ramping=s->switched=false;
    int value=s->ramping?s->from+(prior-s->from)*(int)age/120000:prior;
    if(s->usb!=usb){
        /* USB transitions change case temperature gradually. Linear
         * blending is a UI policy, not a measured thermal time constant. */
        s->usb=usb;s->from=value;s->since=now;s->ramping=value!=target;s->switched=true;
    }
    return value;
}
static inline int climate_median(const int a[3])
{
    int x=a[0],y=a[1],z=a[2];
    if(x>y){int tmp=x;x=y;y=tmp;}
    return y<z?y:x>z?x:z;
}
static inline int climate_follow(int prior,int value,int fine,int fast)
{
    int d=value-prior,mag=d<0?-d:d;
    if(mag>=fast)return value;
    int scale=mag<fine?4:2;
    /* Converge at least one centi-unit instead of freezing a 1 LSB step. */
    int step=(mag+scale-1)/scale;
    return d<0?prior-step:prior+step;
}
enum { CLIMATE_OK,CLIMATE_HELD,CLIMATE_WAIT };
static inline bool climate_consistent(reading_t raw,const air_result_t *a)
{
    if(!raw.valid || !a->hum_ok || !a->temp_ok || raw.rh_centi>10000 ||
       raw.temp_centi< -4000 || raw.temp_centi>8500 || a->temp_centi< -4000 ||
       a->temp_centi>8500 || a->hum_centi>10000)return false;
    /* On the first samples after a warm restart BSEC's dynamic RH can
     * disagree with the raw sensor. The Magnus equation checks plausibility
     * at the compensated temperature. It never supplies the displayed RH. */
    float t=raw.temp_centi*.01f,u=a->temp_centi*.01f;
    float expected=raw.rh_centi*expf(17.62f*(t/(243.12f+t)-u/(243.12f+u)));
    if(expected>10000.f)expected=10000.f;
    return fabsf(a->hum_centi-expected)<=350.f;
}
/* The first LP sample after a scan can briefly undo the heat correction. Only
 * blend the return if the next regular LP reading actually reverses
 * both changes. Never infer a reference temperature or humidity. */
static inline bool climate_tail(climate_t *s,int t,int h,uint32_t now)
{
    if(!s->tail && !s->check_tail)return false;
    uint32_t age=now-s->tail_begin;
    int dt=t-s->temp,dh=h-s->rh;
    bool fits=!s->ramping && dt>=-5 && dt<=25 && dh>=-200 && dh<=15 && age<27000u;
    if(s->check_tail){
        s->check_tail=false;
        int fall=s->edge_temp-t,rise=h-s->edge_rh;
        if(age<2000u || age>5000u || fall<5 || fall>20 || rise<15 || rise>95)fits=false;
    }
    s->tail=fits;
    return fits;
}
/* Bound extra lag to 0.10 C / 0.80 percentage points against the
 * current median. Only slow the warm/dry direction. A return to cooler
 * air or higher RH immediately uses the regular adaptive response. */
static inline int climate_blend(int prior,int v,int limit)
{
    int d=v-prior;
    int delta=d-(d+(d>=0?4:-4))/8;
    return v-(delta>limit?limit:delta< -limit?-limit:delta);
}
static inline int climate_observe(climate_t *s,reading_t *r,const air_result_t *a,
                                  uint32_t now,bool after_reference)
{
    if(!r->valid)return CLIMATE_WAIT;
    int32_t pressure=(int32_t)r->pressure_pa+s->trim.value[TRIM_PA];
    if(pressure>=30000 && pressure<=110000)r->pressure_pa=(uint32_t)pressure;
    else{r->valid=false;return CLIMATE_WAIT;}
    uint32_t gap=now-s->last;
    bool valid=climate_consistent(*r,a);
    bool stable_power=!s->ramping && !s->switched;
    bool same_place=s->last_pa && abs(pressure-(int32_t)s->last_pa)<=18;
    if(!valid || !stable_power || !same_place || (s->count && gap>5500u))
        s->check_tail=s->tail=false;
    if(s->count && gap>9500u){
        s->count=0;
        /* At the first LP output following a reference sweep, the
         * compensation restarts. One warm/dry point often reverses in
         * the next 3 s. Preserve only the previous display pair for
         * that single point. A large change, power transition, general
         * outage or unconfirmed sample never takes this shortcut. */
        if(!s->startup && valid && after_reference && gap<=210000u && stable_power && same_place){
            int dt=(int)a->temp_centi-s->temp;
            int dh=(int)a->hum_centi+s->trim.value[TRIM_RH]-s->rh;
            if(dt>=5 && dt<=40 && dh<=-20 && dh>=-220){
                s->tail_begin=now;s->check_tail=true;
                s->edge_temp=a->temp_centi;s->edge_rh=(int16_t)((int)a->hum_centi+s->trim.value[TRIM_RH]);
                r->temp_centi=(int16_t)s->temp;r->rh_centi=(uint16_t)s->rh;
                return CLIMATE_HELD;
            }
        }
    }
    if(valid){
        int temp=a->temp_centi,rh=(int)a->hum_centi+s->trim.value[TRIM_RH];
        if(rh<0)rh=0;
        if(rh>10000)rh=10000;
        if(s->startup){
            /* Boot self-heating was strongest 3..18 s after the first
             * sample. Continue the actual filter and CSV, but wait to
             * publish temperature and humidity as a pair. Never repeat
             * this gate after a normal HP sweep or power change. */
            if(!s->start_seen){s->first_valid=now;s->start_seen=true;}
            unsigned prev=(s->count+2u)%3u;
            bool steady=s->count && gap>=1700u && gap<=5000u &&
                abs(temp-s->t[prev])<=5 && abs(rh-s->h[prev])<=35;
            s->quiet_pairs=steady?(uint8_t)(s->quiet_pairs+1u):0u;
            uint32_t age=now-s->first_valid;
            if(age>=54000u || (age>=24000u && s->quiet_pairs>=3u))s->startup=false;
        }
        unsigned i=s->count++%3;
        s->t[i]=temp;s->h[i]=rh;
        if(climate_tail(s,temp,rh,now)){
            int pt=s->count<3?temp:climate_median(s->t);
            s->temp=pt<s->temp?climate_follow(s->temp,pt,5,12):climate_blend(s->temp,pt,10);
            int ph=s->count<3?rh:climate_median(s->h);
            s->rh=ph>s->rh?climate_follow(s->rh,ph,22,85):climate_blend(s->rh,ph,80);
        }else if(s->count==1){
            s->temp=temp;s->rh=rh;
        }else if(s->count>=3){
            s->temp=climate_follow(s->temp,climate_median(s->t),6,30);
            s->rh=climate_follow(s->rh,climate_median(s->h),35,150);
        }
        s->last=now;s->last_pa=r->pressure_pa;
    }else if(!s->count)return CLIMATE_WAIT;
    r->temp_centi=(int16_t)s->temp;r->rh_centi=(uint16_t)s->rh;
    if(s->startup){
        if(!valid)s->quiet_pairs=0;
        return CLIMATE_WAIT;
    }
    return valid?CLIMATE_OK:CLIMATE_HELD;
}
static inline int climate_feed(climate_t *s,reading_t *r,const air_result_t *a,uint32_t now)
{return climate_observe(s,r,a,now,false);}
