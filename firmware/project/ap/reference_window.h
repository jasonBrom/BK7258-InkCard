#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Three independent comparisons in hundredths of °C, hundredths of %RH
 * and Pa. A finite window reports short-term spread, never absolute
 * accuracy. Nothing here estimates an offset without a reference. */
enum { REF_TEMP, REF_RH, REF_PA, REF_CHANNELS, REF_N=21 };
enum { REF_WAIT, REF_RECOVERY, REF_POWER, REF_FILL, REF_READY };
typedef struct {
    uint32_t last;
    int median[REF_CHANNELS];
    unsigned spread[REF_CHANNELS];
    uint8_t why,count,ready;
    bool usb;
} reference_t;
typedef struct { int16_t t;uint16_t h;uint32_t p; } ref_point_t;
typedef struct {
    ref_point_t data[REF_N];
    uint32_t last;
    uint8_t count,next,why;
    bool usb;
} reference_log_t;
static inline unsigned reference_limit(unsigned channel)
{
    return channel==REF_TEMP?30u:channel==REF_RH?200u:15u;
}
static inline void reference_add(reference_log_t *log,uint32_t now,bool usb,
                                 unsigned why,int t,unsigned h,unsigned p)
{
    if(why==REF_READY && t>=-4000 && t<=8500 && h<=10000 && p>=30000u && p<=110000u){
        /* The conversion delay is normally 3 s. Do not span a missing
         * cycle, pause or clock reset. The ring's physical order does
         * not matter for a median, minimum or maximum. */
        uint32_t delta=now-log->last;
        if(log->usb!=usb || delta<1800u || delta>4500u)log->count=log->next=0;
        log->last=now;log->usb=usb;
        log->data[log->next]=(ref_point_t){(int16_t)t,(uint16_t)h,p};
        log->next=(log->next+1u)%REF_N;
        if(log->count<REF_N)log->count++;
        log->why=log->count==REF_N?REF_READY:REF_FILL;
        return;
    }
    log->why=why==REF_READY?REF_WAIT:(uint8_t)why;
    log->last=now;log->usb=usb;log->next=log->count=0;
}
static inline void reference_snapshot(const reference_log_t *log,uint32_t now,reference_t *out)
{
    *out=(reference_t){.last=log->last,.usb=log->usb};
    if(now-log->last>7500u)return;
    out->why=log->why;out->count=log->count;
    if(log->count!=REF_N || log->why!=REF_READY)return;
    for(unsigned k=0;k<REF_CHANNELS;k++){
        int v[REF_N];
        for(unsigned j=0;j<REF_N;j++){
            ref_point_t a=log->data[j];
            int x=k==REF_TEMP?a.t:k==REF_RH?(int)a.h:(int)a.p;
            unsigned i=j;
            while(i && v[i-1]>x){v[i]=v[i-1];--i;}
            v[i]=x;
        }
        out->median[k]=v[REF_N/2];
        out->spread[k]=(unsigned)(v[REF_N-1]-v[0]);
        /* A clamped endpoint is not a good anchor for a correction. */
        bool clipped=(k==REF_RH && (!v[0] || v[REF_N-1]==10000)) ||
                     (k==REF_PA && (v[0]==30000 || v[REF_N-1]==110000)) ||
                     (k==REF_TEMP && (v[0]==-4000 || v[REF_N-1]==8500));
        if(!clipped && out->spread[k]<=reference_limit(k))out->ready|=(uint8_t)(1u<<k);
    }
}
static inline int reference_round(int v,unsigned channel)
{
    if(channel==REF_PA)return v;
    return (v<0?-1:1)*(((v<0?-v:v)+5)/10*10);
}
