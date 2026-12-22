/* Compare two release policies using exactly the same measured LP input. */
#include "air_stable.h"
#include "reference212.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    air_filter_t state={0};
    ref212_filter_t prev={0};
    unsigned id,t,r,rh,iq,acc,ppb,tv_ok,climate,mark;
    int temp;
    while(scanf("%u%u%u%d%u%u%u%u%u%u%u",&id,&t,&r,&temp,&rh,&iq,&acc,
                &ppb,&tv_ok,&climate,&mark)==11){
        env_report_t e={.env={.gas_ohm=r,.valid=true,.gas=GAS_VALID},
            .q={.valid=true,.accuracy=(uint8_t)acc,.time=t,.temp_ok=!!(climate&1u),
                .hum_ok=!!(climate&2u),.stabilized=true,.run_in=true,
                .temp_centi=(int16_t)temp,.hum_centi=(uint16_t)rh,.iaq10=(uint16_t)iq,
                .tvoc=tv_ok,.tvoc_ppb=ppb,.tvoc_accuracy=tv_ok?1:0},
            .resumed_reference=!!mark};
        env_report_t a=e,b=e;
        ref212_filter(&prev,&a);
        /* One-step monotonicity audit. A worse median must use the
         * ordinary gain starting from the very same display state. */
        air_filter_t plain=state;
        plain.ease=false;
        b.resumed_reference=false;
        air_filter(&plain,&b);
        uint32_t prior=state.filtered,before=state.ppb;
        air_filter(&state,&e);
        uint32_t med=air_med3(state.values[0],state.values[1],state.values[2]);
        unsigned up=state.samples>=3 && med>prior;
        assert(e.index10>=b.index10 && e.index10<=5000);
        assert(!up || (e.index10==b.index10 && !e.post_scan));
        assert(!tv_ok || (e.ppb>=b.ppb && e.ppb<=10000000u));
        if(tv_ok && state.tv_samples>=3 && air_med3(state.tv[0],state.tv[1],state.tv[2])>before)
            assert(e.ppb==b.ppb);
        assert(e.q.iaq10==iq && e.q.tvoc_ppb==ppb && e.env.gas_ohm==r);
        printf("%u %u %u %u %u %u %u %u\n",id,a.index10,e.index10,a.ppb,e.ppb,
               e.post_scan?1:0,up,e.index10>b.index10);
    }
    return ferror(stdin) || !feof(stdin);
}
