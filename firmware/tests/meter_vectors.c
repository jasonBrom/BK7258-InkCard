/* Firmware reference implementation, compiled on a host. */
#include "reference_window.h"
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
static uint32_t seed=349581u;
static int n(int max){seed=1664525*seed+1013904223u;return (int)((seed>>8)%(unsigned)max);}
int main(void){
    for(int i=0;i<300;i++){
        reference_log_t log={0};reference_t snap;
        uint32_t time=UINT32_MAX-34000u;
        int t=-3999+n(12390),h=1+n(9700),p=31300+n(77000);
        for(int j=0;j<REF_N;j++){
            int a=t+n(i%47+1),b=h+n(i%237+1),c=p+n(i%21+1);
            if(!j && !(i%31))a=-4000;
            if(!j && !(i%23))b=10000;
            if(!j && !(i%29))c=110000;
            reference_add(&log,time+=3000u,true,REF_READY,a,(unsigned)b,(unsigned)c);
            printf("%d %d %d ",a,b,c);
        }
        reference_snapshot(&log,time+40,&snap);assert(snap.count==REF_N);
        for(unsigned k=0;k<3;k++)printf("%d %u %d %d ",snap.median[k],snap.spread[k],
            !!(snap.ready&(1u<<k)),reference_round(snap.median[k],k));
        putchar('\n');
    }
    return 0;
}
