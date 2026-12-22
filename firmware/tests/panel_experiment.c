/* OFFLINE display experiments only. Feed recorded BSEC responses unchanged. */
#include <stdio.h>
#include <stdint.h>
#include <assert.h>
#include <stdlib.h>
static unsigned policy;
#include "air_stable.h"

int main(void)
{
    air_filter_t f[5]={{0}};
    unsigned at,ohm,iaq,voc,va,ticket,mature,seq;
    int temp,rh;
    while(scanf("%u%u%u%u%u%u%d%d%u%u",&seq,&at,&ohm,&iaq,&voc,&va,&temp,&rh,&ticket,&mature)==10){
        assert(ohm && iaq<=5000 && va<=3 && ticket<=1 && mature<=1);
        printf("%u",seq);
        for(policy=0;policy<5;policy++){
            env_report_t e={.env={.valid=true,.gas=GAS_VALID,.gas_ohm=ohm},.resumed_reference=ticket,
                .mature_return=mature,.q={.valid=true,.accuracy=3,.temp_ok=true,.hum_ok=true,.comp_ok=true,
                .stabilized=true,.run_in=true,.iaq10=iaq,.tvoc_ppb=voc,.tvoc=va!=0,.tvoc_accuracy=va,
                .time=at,.temp_centi=temp,.hum_centi=rh}};
            air_filter(f+policy,&e);
            printf(",%u,%u,%u",e.index10,e.ppb,e.post_scan);
        }
        puts("");
    }
    return !feof(stdin);
}
