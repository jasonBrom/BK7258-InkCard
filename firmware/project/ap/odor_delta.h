/* Single-sensor event detector, research build. C99, no heap, no floating point.
 * Feed BSEC_OUTPUT_COMPENSATED_GAS x1000 at LP 3 seconds. Raw ohms are
 * used for rebound, dry-air and short-drop checks.
 * Negative excursions only. This is NOT a smoke alarm or gas identification.
 * A caller must gate post-scan, unstable, running-in, invalid and moved samples. */
#ifndef INK_ODOR_DELTA_H
#define INK_ODOR_DELTA_H
#include <stdint.h>
#include <string.h>
enum { OD_WAIT,OD_LEARN,OD_QUIET,OD_WATCH,OD_EVENT,OD_CLIMATE,OD_COOL,OD_STALE };
enum { OD_HISTORY=43, OD_LEARN_FRAMES=100 };
typedef struct {int16_t x,t,h;} od_pt;
typedef struct {
    uint32_t ms,age,raw[28],raw_base;
    od_pt p[OD_HISTORY],base;
    int16_t limit;
    uint16_t n,head,credit,release,cool,climate,active,impulse;
    int16_t anchor,back;
} od_ctx;
typedef struct {
    int state,drop,limit,dh,dt,edge,shifted;
} od_out;
static inline int od_abs(int x){return x<0?-x:x;}
static inline int od_clip(int x,int a,int b){return x<a?a:x>b?b:x;}
static inline int od_mid(int *a,int n){
    for(int i=1;i<n;i++){int z=a[i],j=i;while(j && a[j-1]>z){a[j]=a[j-1];j--;}a[j]=z;}
    return a[n/2];
}
static inline od_pt od_prev(const od_ctx *s,int lag){
    return s->p[(s->head+OD_HISTORY-1-lag)%OD_HISTORY];
}
static inline od_pt od_center(const od_ctx *s,int lag,int n){
    int x[15],t[15],h[15];
    for(int i=0;i<n;i++){od_pt v=od_prev(s,lag+i);x[i]=v.x;t[i]=v.t;h[i]=v.h;}
    od_pt v={(int16_t)od_mid(x,n),(int16_t)od_mid(t,n),(int16_t)od_mid(h,n)};
    return v;
}
static inline void od_reset(od_ctx *s){memset(s,0,sizeof *s);}
static inline uint32_t od_raw_mid(const uint32_t *v,int n){
    int tmp[15];
    for(int i=0;i<n;i++)tmp[i]=(int)v[i];
    return (uint32_t)od_mid(tmp,n);
}
/* A falling RH can move the compensated signal with no corresponding
 * raw drop. A moderate drying/heating transient then counts as climate. */
static inline int od_climate_change(int dh,int dt,uint32_t recent,uint32_t base){
    if(od_abs(dh)>=250 || od_abs(dt)>=65)return 1;
    int unconfirmed=!base || !recent || 100ull*recent>98ull*base;
    return (dh<=-100 || od_abs(dt)>=30) && unconfirmed;
}
/* Ordinary onsets require the raw median to corroborate the sign of the
 * change. Zero on both sides is the old compensated-only diagnostic API. */
static inline int od_support(uint32_t recent,uint32_t base){
    return (!recent && !base) || (recent && base && 100ull*recent<=98ull*base);
}
/* Three consecutive low raw values with a deeper core. This second
 * check is only available after a stable lead-in and BSEC agreement. */
static inline int od_raw_group(const od_ctx *s){
    int v[7];
    for(int j=0;j<7;j++)v[j]=(int)s->raw[j+5];
    int ref=od_mid(v,7);
    if(ref<1)return 0;
    for(int j=0;j<7;j++)if(200ull*od_abs(v[j]-ref)>3ull*ref)return 0;
    unsigned run=0,strong=0;
    for(int j=0;j<5;j++){
        uint32_t o=s->raw[j];
        if(!o)return 0;
        if(200ull*o<=195ull*ref){
            ++run;
            /* The deepest sample must already have a following reading.
             * A new isolated spike cannot complete a marginal sequence. */
            if(j && 100ull*o<=96ull*ref)strong=1;
            if(run>=3 && strong)return 1;
        }else run=strong=0;
    }
    return 0;
}
/* A short, progressive drop can be lost while the ordinary evidence
 * counter is filling. Require a stable lead-in, three descending readings
 * and a local climate check. Any large recent disturbance stays on the
 * original, slower evidence path. */
static inline int od_short_step(const od_ctx *s,od_out y){
    if(s->climate || y.limit>20 || 2*y.drop<y.limit)return 0;
    od_pt a=od_prev(s,0),b=od_prev(s,1),c=od_prev(s,2);
    if(a.x>b.x+1 || b.x>c.x+1 || c.x-a.x<2)return 0;
    od_pt pre=od_center(s,5,7),old=od_center(s,12,7);
    if(od_abs(pre.x-old.x)>4)return 0;
    int direct=4*y.drop>=3*y.limit && pre.x-a.x>=y.limit &&
               (pre.x-b.x)*4>=3*y.limit && (pre.x-c.x)*2>=y.limit;
    if(!direct && ((pre.x-a.x)*3<2*y.limit || (pre.x-b.x)*2<y.limit ||
                   pre.x-c.x<3 || !od_raw_group(s)))return 0;
    for(int j=0;j<12;j++){
        od_pt p=od_prev(s,j);
        if((j>=5 && od_abs(p.x-pre.x)>4) || od_abs(p.t-pre.t)>20 ||
           od_abs(p.h-pre.h)>80)return 0;
    }
    return 1;
}
static inline od_out od_step_raw(od_ctx *s,uint32_t ms,int x,int t,int h,int ok,int floor_x1000,uint32_t ohm){
    od_out y={0};
    if(!ok || x<1000 || x>=12000 || t< -4000 || t>8500 || h<0 || h>10000){
        od_reset(s);return y;
    }
    /* Reject duplicated timestamps and avoid joining non-contiguous windows. */
    uint32_t dt=ms-s->ms;
    if(s->n && (dt<2000 || dt>4500))od_reset(s);
    s->ms=ms;
    /* A single low RAW point can leave a long tail in the compensated
     * signal. Only veto when the raw reading immediately returns. */
    if(s->impulse)--s->impulse;
    if(ohm && s->raw[0] && s->raw[1] && 100ull*s->raw[0]<=95ull*s->raw[1] &&
       100ull*s->raw[0]<=95ull*ohm && 100ull*ohm>=97ull*s->raw[1] &&
       100ull*ohm<=103ull*s->raw[1])s->impulse=8;
    memmove(s->raw+1,s->raw,27*sizeof *s->raw);s->raw[0]=ohm;
    od_pt p={(int16_t)x,(int16_t)t,(int16_t)h};
    s->p[s->head]=p;s->head=(s->head+1)%OD_HISTORY;
    if(s->n<OD_LEARN_FRAMES)++s->n;
    if(s->n<OD_LEARN_FRAMES){y.state=OD_LEARN;return y;}
    od_pt now=od_center(s,0,3);
    if(s->anchor){
        if(now.x>=s->anchor)++s->back;else s->back=0;
        if(s->back>=5)s->anchor=s->back=0;
        y.shifted=s->anchor!=0;
    }
    if(!s->active && !s->credit){
        od_pt prev=od_center(s,13,15),older=od_center(s,28,15);
        /* Let the reference reach back to ~105 s on a gentle decline.
         * Use the recent window during a rise; bound single-window offsets. */
        prev.x=(int16_t)(prev.x+od_clip(older.x-prev.x,0,floor_x1000/2));
        int span[15];
        for(int i=0;i<15;i++)span[i]=od_abs(od_prev(s,13+i).x-od_prev(s,19+i).x);
        s->base=prev;
        s->raw_base=od_raw_mid(s->raw+13,15);
        s->limit=(int16_t)od_clip(4+3*od_mid(span,15),od_clip(floor_x1000,5,60),120);
    }
    y.drop=s->base.x-now.x;y.limit=s->limit;
    y.dh=now.h-s->base.h;y.dt=now.t-s->base.t;
    if(od_abs(y.dh)>=250 || od_abs(y.dt)>=65)s->climate=15;
    else if(s->climate)--s->climate;
    /* Only a large environmental excursion holds for 45 s. A later,
     * independently confirmed gas drop can supersede a mild change. */
    uint32_t recent=od_raw_mid(s->raw,3);
    int climate=s->climate || od_climate_change(y.dh,y.dt,recent,s->raw_base);
    if(s->cool){s->cool--;y.state=OD_COOL;return y;}
    if(s->active){
        s->age+=dt;
        if(y.drop*3<=y.limit)++s->release;else s->release=0;
        if(s->release>=5){
            s->credit=s->release=s->active=0;s->cool=OD_HISTORY;
            y.state=OD_COOL;return y;
        }
        /* Re-arm locally, keeping a separate unresolved-shift flag until
         * recovery to the first pre-event level or a hard reset. */
        if(s->age>=900000u){
            if(!s->anchor)s->anchor=(int16_t)(s->base.x-s->limit/3);
            s->credit=s->release=s->active=0;s->cool=OD_HISTORY;
            y.state=OD_STALE;y.shifted=1;return y;
        }
        if(climate)s->active=2;
        y.state=s->active==2?OD_CLIMATE:OD_EVENT;return y;
    }
    if(s->impulse || (!climate && !od_support(recent,s->raw_base))){
        s->credit=0;
        y.state=y.drop*4>=3*y.limit?OD_WATCH:OD_QUIET;
        return y;
    }
    if(y.drop>=y.limit*2)s->credit+=4;
    else if(y.drop>=y.limit)s->credit+=3;
    else if(y.drop*4>=y.limit*3)s->credit++;
    else s->credit=s->credit>2?s->credit-2:0;
    if(s->credit>=10 || (!climate && od_short_step(s,y))){
        s->active=climate?2:1;s->age=0;y.edge=s->active;
        y.state=s->active==2?OD_CLIMATE:OD_EVENT;
    }else y.state=s->credit?OD_WATCH:OD_QUIET;
    return y;
}
static inline od_out od_step(od_ctx *s,uint32_t ms,int x,int t,int h,int ok,int floor_x1000){
    return od_step_raw(s,ms,x,t,h,ok,floor_x1000,0);
}
#endif
