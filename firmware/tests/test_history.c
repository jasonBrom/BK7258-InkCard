/* Compare algorithm histories on one identical future input trace.
 * Every state here is made locally with public BSEC calls in RAM. The
 * production grade/time rules still apply on the real board. These
 * experimental end-of-run snapshots never leave this test process. */
#include <stdio.h>
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include "air_stable.h"
#include "air.c"
typedef struct {
    uint32_t at,pa,ohm;
    int16_t temp;
    uint16_t h,c,d;
    uint8_t gas,kind;
    int16_t extra;
} step_t;
_Static_assert(sizeof(step_t)==24, "unexpected input layout");
static const step_t early[]={
#include "earlier.inc"
};
static const step_t recent[]={
#include "recent.inc"
};
static const step_t trial[]={
#include "trial.inc"
};
static baseline_t held;
static unsigned from;
uint32_t sensors_identity(void){return 0xAB12u;}
bool baseline_save(unsigned i,const void*d,unsigned n)
{ (void)i;(void)d;(void)n; abort(); }
bool baseline_load(unsigned i,void*d,unsigned n)
{
    if(i!=0 || !from)return false;
    assert(n==sizeof held);
    memcpy(d,&held,n);
    return true;
}
static void begin(void)
{
    /* New uptime domain. Ignore production autosaves but exercise the
     * genuine version/CRC/config checks on a state built in this process. */
    clock_ns=last_tick=last_save=0;
    attempted_save=save_deferred=false;
    assert(air_init() && air.restored==!!from);
    calibration_key=0;
}
static void prime(void)
{
    assert(iaq_ready(&air) && !air.error && air.accuracy<=3 && air.accuracy>=1);
    held=(baseline_t){.magic=BASELINE_MAGIC,.version=version,.cfg=cfg,.generation=++from};
    assert(bsec_get_state(instance,0,held.data,sizeof held.data,scratch,sizeof scratch,&held.length)==BSEC_OK);
    held.crc=badge_crc32(&held,offsetof(baseline_t,crc));
    assert(check(&held));
}
static void run(unsigned seed,unsigned phase,const step_t *a,unsigned count)
{
    begin();
    for(unsigned i=0;i<count;i++){
        const step_t *x=a+i;
        air_plan_t p;
        assert(air_plan(x->at,&p) && p.temperature==x->c && p.duration==x->d && p.heater);
        reading_t r={.temp_centi=x->temp,.rh_centi=x->h,.pressure_pa=x->pa,.gas_ohm=x->ohm,
            .gas=(gas_state_t)x->gas,.valid=x->pa>=30000 && x->pa<=110000};
        if(!air_result().control){
            air_heat(x->extra);
            if(x->kind==1)(void)air_process_climate(r);
            else if(x->kind==0)(void)air_process(r);
            else assert(x->kind==2 && phase==1);
        }
        assert(air.error>=0);
        if(phase==0 || i==count-1){
            printf("%u,%u,%u,%d,%d,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%u\n",seed,phase,i+1,
                air.control,air.error,(unsigned)iaq_ready(&air),air.iaq10,air.accuracy,
                (unsigned)air.tvoc_ppb,air.tvoc_accuracy,(unsigned)air.eco2_ppm,air.eco2_accuracy,
                (unsigned)air.static10,air.stabilized,air.temp_centi,air.hum_centi);
        }
    }
    if(phase)prime();
}
int main(void)
{
    assert(N(early)==3101 && N(recent)==862 && N(trial)>450);
    for(unsigned pass=0;pass<4;pass++){
        from=0;
        if(pass&1)run(pass,1,early,N(early));
        if(pass&2)run(pass,2,recent,N(recent));
        run(pass,0,trial,N(trial));
    }
    return 0;
}
