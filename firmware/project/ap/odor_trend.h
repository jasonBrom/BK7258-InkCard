#ifndef INK_ODOR_TREND_H
#define INK_ODOR_TREND_H
#include "odor_delta.h"
/* Additional fixed-position trend. Report separately from the faster path. */
typedef struct {
    od_pt hist[40],buf[5];
    uint32_t raw_hist[40],raw_buf[5];
    uint32_t last;
    uint16_t have,used,yes,no,active,guard;
    od_out view;
} ot_ctx;
static inline od_pt ot_center(const od_pt *p,int n){
    int x[9],t[9],h[9];
    for(int i=0;i<n;i++){x[i]=p[i].x;t[i]=p[i].t;h[i]=p[i].h;}
    od_pt v={(int16_t)od_mid(x,n),(int16_t)od_mid(t,n),(int16_t)od_mid(h,n)};
    return v;
}
static inline od_out ot_step_checked(ot_ctx *s,uint32_t ms,int x,int t,int h,int ok,int impulse,uint32_t ohm){
    uint32_t dt=ms-s->last;
    if(!ok || x<1000 || x>=12000 || t< -4000 || t>8500 || h<0 || h>10000){
        memset(s,0,sizeof *s);return s->view;
    }
    if((s->used||s->have) && (dt<2000 || dt>4500))memset(s,0,sizeof *s);
    s->last=ms;
    /* A new trend must not depend on an isolated impulse inside any of
     * the three most recent 5-frame blocks. Keep existing events live. */
    if(impulse)s->guard=15;
    else if(s->guard)--s->guard;
    od_out *y=&s->view;
    y->edge=0;
    if(s->have<40)y->state=OD_LEARN;
    od_pt pt={(int16_t)x,(int16_t)t,(int16_t)h};
    s->raw_buf[s->used]=ohm;
    s->buf[s->used++]=pt;
    if(s->used<5)return *y;
    s->used=0;
    if(s->have==40){
        memmove(s->hist,s->hist+1,sizeof(od_pt)*39);
        memmove(s->raw_hist,s->raw_hist+1,sizeof(uint32_t)*39);
    }else ++s->have;
    s->hist[s->have-1]=ot_center(s->buf,5);
    s->raw_hist[s->have-1]=od_raw_mid(s->raw_buf,5);
    if(s->have<40)return *y;
    od_pt a=ot_center(s->hist,9),b=ot_center(s->hist+37,3);
    int dev[9];for(int i=0;i<9;i++)dev[i]=od_abs(s->hist[i].x-a.x);
    y->drop=a.x-b.x;y->limit=od_clip(5*od_mid(dev,9),16,120);
    y->dh=b.h-a.h;y->dt=b.t-a.t;
    uint32_t recent=od_raw_mid(s->raw_hist+37,3),base=od_raw_mid(s->raw_hist,9);
    int climate=od_climate_change(y->dh,y->dt,recent,base);
    int pending=!climate && !od_support(recent,base) && y->drop>=y->limit;
    if(s->active){
        if(y->drop*2<y->limit)++s->no;else s->no=0;
        if(s->no>=3)s->no=s->active=s->yes=0;
        else if(climate)s->active=2;
    }else{
        if(!s->guard && !pending && y->drop>=y->limit)++s->yes;else s->yes=0;
        if(s->yes>=3){s->active=climate?2:1;y->edge=s->active;}
    }
    y->state=s->active?(s->active==1?OD_EVENT:OD_CLIMATE):((s->yes||pending)?OD_WATCH:OD_QUIET);
    return *y;
}
static inline od_out ot_step(ot_ctx *s,uint32_t ms,int x,int t,int h,int ok){
    return ot_step_checked(s,ms,x,t,h,ok,0,0);
}
#endif
