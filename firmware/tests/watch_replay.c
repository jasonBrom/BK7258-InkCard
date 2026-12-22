/* Measured LP baseline, controlled changes inserted *after* BSEC. These test
 * application timing/guards only. They are not real exposures or ground truth. */
#include "monitor.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum { LIMIT=1000 };
static air_result_t base[LIMIT];
static unsigned count;
static int one(int start,int length,int amount,int humid,int *off)
{
    odor_watch_t w={0};
    int trigger=-1,release=-1;
    for(int i=0;i<(int)count;i++){
        air_result_t q=base[i];
        if(i>=start && i<start+length){
            q.gas_log+=amount;
            q.hum_centi+=humid;
        }
        odor_view_t v=odor_feed(&w,&q);
        if(v.state==ODOR_UP || v.state==ODOR_DROP){
            assert(i>=start && v.events==1 && v.state==(amount>0?ODOR_UP:ODOR_DROP));
            if(trigger<0)trigger=i;
        }else if(trigger>=0 && release<0)release=i;
    }
    if(off)*off=release<0?-1:(int)(base[release].time-base[start+length].time);
    return trigger<0?-1:(int)(base[trigger].time-base[start].time);
}
int main(void)
{
    unsigned t,valid,ready,comp,humid;
    int signal,temp;
    while(count<LIMIT && scanf("%u %u %u %u %u %d %d",&t,&valid,&ready,&comp,&humid,&signal,&temp)==7)
        base[count++]=(air_result_t){.time=t,.valid=valid,.stabilized=ready,.comp_ok=comp,.temp_ok=valid,
            .hum_ok=valid,.hum_centi=humid,.gas_log=signal,.temp_centi=temp};
    assert(count>=550 && count<=LIMIT);
    assert(one(300,0,0,0,NULL)<0);
    unsigned pos=0,pulse=0,climate=0;
    int shortest=999999,longest=0,loff=999999,hoff=0;
    for(int s=270;s<=470;s+=10){
        for(int phase=0;phase<5;phase++){
            for(int sign=-1;sign<=1;sign+=2){
                int off=0;
                int on=one(s+phase,30,sign*180,0,&off);
                assert(on>=0 && on<=36000 && off>=0 && off<52000);
                if(on<shortest)shortest=on;
                if(on>longest)longest=on;
                if(off<loff)loff=off;
                if(off>hoff)hoff=off;
                pos++;
                for(int len=1;len<=2;len++){
                    assert(one(s+phase,len,sign*350,0,NULL)<0);
                    pulse++;
                }
                assert(one(s+phase,20,sign*180,480,NULL)<0);climate++;
            }
        }
    }
    printf("Measured background: %u frames with no original events.\n",count);
    printf("Synthetic post-BSEC changes using offsets +/-0.180 for 90 s: %u detections, onset %d..%d ms, release %d..%d ms.\n",pos,shortest,longest,loff,hoff);
    printf("PASS %u short glitches ignored, %u concurrent humidity changes suppressed. No physical odour labels.\n",pulse,climate);
}
