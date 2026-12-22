/* Check the public BSEC output ID, signal, and accuracy against the
 * firmware at both extremes of a synthetic LP series. No sensor or flash. */
#include "monitor.h"
#include "bsec_interface.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

_Static_assert(BSEC_OUTPUT_CO2_EQUIVALENT==3 && BSEC_OUTPUT_TVOC_EQUIVALENT==31 &&
               BSEC_OUTPUT_STATIC_IAQ==2,"BSEC 3.3 target channel IDs");
static bsec_output_t captured[32];
static unsigned count[32];
bsec_library_return_t __real_bsec_do_steps(void *,const bsec_input_t *,uint8_t,bsec_output_t *,uint8_t *);
bsec_library_return_t __wrap_bsec_do_steps(void *p,const bsec_input_t *in,uint8_t n,bsec_output_t *out,uint8_t *used) {
    memset(count,0,sizeof count);
    bsec_library_return_t rc=__real_bsec_do_steps(p,in,n,out,used);
    assert(rc>=0);
    for(unsigned i=0;i<*used;i++){
        unsigned id=out[i].sensor_id;
        if(id<32){captured[id]=out[i];count[id]++;}
    }
    return rc;
}
static uint8_t state[2][512];
static unsigned size[2];
bool baseline_load(unsigned slot,void *buf,unsigned n) {
    if(slot>=2||n!=size[slot])return false;
    memcpy(buf,state[slot],n);return true;
}
bool baseline_save(unsigned slot,const void *p,unsigned n) {
    assert(slot<2 && n<=sizeof state[slot]);
    size[slot]=n;memcpy(state[slot],p,n);return true;
}
uint32_t sensors_identity(void){return 17;}
static void check(unsigned id,uint32_t value,uint8_t grade,unsigned factor) {
    assert(id<32 && count[id]==1 && captured[id].accuracy==grade);
    assert((uint32_t)(captured[id].signal*factor+0.5f)==value);
}
int main(void){
    unsigned paired=0,near=0,far=0,low=0,high=0,exact=0;
    uint32_t ms=10000;
    assert(air_init());
    puts("synthetic LP input, raw API channel checks only");
    for(unsigned i=0;i<17100u;i++) {
        if(i==8400){ms+=95000;assert(air_init()&&air_result().restored);}
        air_plan_t p;
        assert(air_plan(ms,&p));
        unsigned scale=i<8400?100000+(i%100)*300:i<14500?145000-(i-8400)*20:23000+(i-14500)*52;
        reading_t s={true,GAS_VALID,2024,5120,102066,scale};
        assert(air_process(s));
        ms=air_next();
        air_result_t a=air_result();
        if(!tvoc_ready(&a)||!eco2_ready(&a)||!static_iaq_ready(&a))continue;
        check(2,a.static10,a.static_accuracy,10);
        check(3,a.eco2_ppm,a.eco2_accuracy,1);
        check(31,a.tvoc_ppb,a.tvoc_accuracy,1);
        int d=abs((int)a.eco2_ppm-(int)a.tvoc_ppb);
        if(!paired || i%2000==0 || (d<16&&!near)|| (!exact&&!d))
            printf("sample=%u gas=%u ohm IAQx10=%u ID2_x10=%u ID3_ppm=%u ID31_ppb=%u\n",i,scale,a.iaq10,
                   (unsigned)a.static10,(unsigned)a.eco2_ppm,(unsigned)a.tvoc_ppb);
        paired++;near+=d<16;far+=d>100;low+=a.iaq10<1000;high+=a.iaq10>=2500;exact+=!d;
    }
    printf("matched=%u near=%u same_integer=%u far=%u low_IAQ=%u high_IAQ=%u\n",paired,near,exact,far,low,high);
    assert(paired>13000 && far && low && high);
    puts("PASS BSEC public outputs (IDs 2, 3, 31) and accuracy checked before display");
    return 0;
}
