/* Feed recorded *qualified* BSEC outputs through the UI stage.
 * A separate, non-causal comparison shows which points the pre-BSEC
 * thermal guard would have excluded. This cannot recreate its baseline. */
#include "air_stable.h"
#include <stdio.h>
int main(void){
    uint32_t ms,ohm,prev=0,last=0;
    unsigned index,ok,post;air_filter_t f={0},pure={0};recovery_t g={0};
    while(scanf("%u%u%u%u%u",&ms,&ohm,&index,&ok,&post)==5){
        if(post==2){f=pure=(air_filter_t){0};g=(recovery_t){0};prev=0;}
        if(post==1)g=(recovery_t){.active=true,.start=ms,.before=prev};
        env_report_t r={.q={.time=ms,.valid=ok!=0,.accuracy=1,.stabilized=true,.run_in=true,.iaq10=(uint16_t)index},
            .env={.valid=ohm>0,.gas=ohm?GAS_VALID:GAS_INVALID,.gas_ohm=ohm}};
        bool was=g.active;
        bool wait=air_recovering(&g,ms,r.env);
        r.resumed_reference=was && !wait && g.before;
        env_report_t a=r;
        air_filter(&pure,&a);
        if(!wait)air_filter(&f,&r);
        if(!wait && ohm){prev=ohm;last=ms;}
        printf("%u %u %u %u\n",a.filtered?a.index10:65535,wait,r.filtered?r.index10:65535,ms-last);
    }
    return 0;
}
