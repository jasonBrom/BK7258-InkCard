#include "reference_window.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int diff(const void *pa,const void *pb)
{
    int a=*(const int*)pa,b=*(const int*)pb;
    return (a>b)-(a<b);
}
static uint32_t seed=17;
static int randpt(unsigned max){seed=1664525u*seed+1013904223u;return (int)((seed>>8)%max);}
int main(void)
{
    reference_log_t d={0};
    reference_t s;
    reference_snapshot(&d,0,&s);
    assert(!s.count && !s.ready && s.why==REF_WAIT);
    uint32_t t=UINT32_MAX-37000u;
    int rows[REF_CHANNELS][REF_N]={0};
    for(unsigned j=0;j<1300;j++){
        int in[3]={-155+randpt(j%31+1),8020+randpt(j%251+1),91000+randpt(j%23+1)};
        t+=3000;
        reference_add(&d,t,true,REF_READY,in[0],(unsigned)in[1],(unsigned)in[2]);
        reference_snapshot(&d,t+120,&s);
        assert(s.usb && s.count==(j+1<REF_N?j+1:REF_N));
        assert(s.why==(j+1<REF_N?REF_FILL:REF_READY));
        for(unsigned k=0;k<3;k++){
            memmove(rows[k],rows[k]+1,(REF_N-1u)*sizeof(int));
            rows[k][REF_N-1]=in[k];
            if(j+1>=REF_N){
                int q[REF_N];memcpy(q,rows[k],sizeof q);qsort(q,REF_N,sizeof(int),diff);
                assert(s.median[k]==q[REF_N/2]);
                assert(s.spread[k]==(unsigned)(q[REF_N-1]-q[0]));
                assert(!!(s.ready&(1u<<k))==(s.spread[k]<=reference_limit(k)));
            }else assert(!s.ready);
        }
    }
    reference_snapshot(&d,t+7501u,&s);assert(s.why==REF_WAIT && !s.count && !s.ready);
    for(unsigned why=0;why<=2;why++){
        reference_add(&d,t+=3000,true,why,2400,5500,101000);
        reference_snapshot(&d,t,&s);assert(s.why==why && !s.count && !s.ready);
    }
    for(unsigned i=0;i<REF_N;i++)
        reference_add(&d,t+=3000,true,REF_READY,2400,5500u+(i==3?201:0),101000);
    reference_snapshot(&d,t,&s);assert(s.ready==5 && s.median[1]==5500 && s.spread[1]==201);
    reference_add(&d,t+=3000,false,REF_READY,2400,5500,101000);
    reference_snapshot(&d,t,&s);assert(!s.usb && s.count==1 && !s.ready);
    reference_add(&d,t+=3000,false,REF_READY,2400,5500,101000);assert(d.count==2);
    reference_add(&d,t+=4501,false,REF_READY,2400,5500,101000);assert(d.count==1);
    reference_add(&d,t+=3000,false,REF_READY,2400,10001,101000);assert(!d.count);
    reference_add(&d,t+=3000,false,REF_READY,2400,5000,0);assert(!d.count);
    for(unsigned i=0;i<REF_N;i++)
        reference_add(&d,t+=3000,false,REF_READY,8500,10000,30000);
    reference_snapshot(&d,t,&s);assert(!s.ready && s.why==REF_READY);
    for(unsigned i=0;i<REF_N;i++)
        reference_add(&d,t+=3000,false,REF_READY,-2500+(i==2?30:0),5000+(i==9?200u:0u),100000+(i==2?15u:0u));
    reference_snapshot(&d,t,&s);assert(s.ready==7 && s.median[0]==-2500);
    assert(reference_round(-155,REF_TEMP)==-160 && reference_round(-154,REF_TEMP)==-150);
    assert(reference_round(5045,REF_RH)==5050 && reference_round(98765,REF_PA)==98765);
    puts("PASS instrument comparison 1300 rolling medians, 3 channels, signed rounding, spread, clipped endpoints, power, interference, stale & wrap");
}
