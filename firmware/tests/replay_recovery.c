/* Paired comparisons: same BSEC samples, ordinary display vs. display
 * aware of the confirmed HP<->LP switch. Never re-run a different baseline. */
#include "air_stable.h"
#include <stdio.h>
int main(void)
{
    air_filter_t prior={0},after={0};
    unsigned t,r,humidity,iaq,switching;
    int temperature;
    while(scanf("%u%u%d%u%u%u",&t,&r,&temperature,&humidity,&iaq,&switching)==6){
        if(switching==2)prior=after=(air_filter_t){0};
        env_report_t a={.env={.gas_ohm=r,.valid=true,.gas=GAS_VALID},
            .q={.valid=true,.accuracy=2,.time=t,.temp_ok=true,.hum_ok=true,.stabilized=true,
            .run_in=true,.temp_centi=(int16_t)temperature,.hum_centi=(uint16_t)humidity,.iaq10=(uint16_t)iaq}};
        env_report_t b=a;b.resumed_reference=switching==1;
#ifdef AUDIT_DETAIL
        /* Counterfactual for a *single step* using the same prior state.
         * Disable only the post-scan ease, retaining the median and IIR. */
        air_filter_t step=after;
        step.ease=false;
        env_report_t plain=a;
        air_filter(&step,&plain);
        unsigned prev=after.filtered;
        unsigned continuous=after.samples && (uint32_t)(t-after.last)<=5500u;
#endif
        air_filter(&prior,&a);air_filter(&after,&b);
#ifdef AUDIT_DETAIL
        unsigned m=air_med3(after.values[0],after.values[1],after.values[2]);
        if(plain.index10>b.index10 || (continuous && m>prev && b.index10!=plain.index10))
            return 2;
        printf("%u %u %d %u %u %u %u\n",a.index10,b.index10,after.ease?1:0,
               plain.index10,prev,m,continuous);
#else
        printf("%u %u %d\n",a.index10,b.index10,after.ease?1:0);
#endif
    }
}
