#include "air.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static unsigned char data[2][512];
static unsigned size[2], writes, static_count, qualified_static;
static bool broken;
bool baseline_save(unsigned s,const void *buf,unsigned len){
    assert(s<2 && len<=512);writes++;
    memcpy(data[s],buf,len);size[s]=len;if(broken)data[s][5]^=1;return true;
}
bool baseline_load(unsigned s,void *dst,unsigned n){
    if(size[s]!=n)return false;
    memcpy(dst,data[s],n);return true;
}
static uint32_t uid=1234;
uint32_t sensors_identity(void){return uid;}
int main(void){
    unsigned paired=0,distinct=0;
    int min_delta=100000000,max_delta=-100000000;

    unsigned equivalent=0;
    setbuf(stdout,NULL);
    int ok=air_init();printf("BSEC boot=%d return=%d\n",ok,air_result().error);assert(ok);
    uint32_t t=0xffff0000u;
    reading_t r={true,GAS_VALID,2300,5000,101300,135000};
    unsigned count=0,highest_accuracy=0;
    for(unsigned i=0;i<23000;i++){
        air_plan_t p;
        bool planned=air_plan(t,&p);
        if (i<2) printf("plan=%d profile=%d C, %d ms, heater=%d, OS=%u/%u/%u, step=%u ms, rc=%d\n",
            planned,p.temperature,p.duration,p.heater,p.os_t,p.os_h,p.os_p,(unsigned)(air_next()-t),air_result().error);
        assert(planned);assert(!air_result().eco2 && !air_result().eco2_ppm && !air_result().eco2_accuracy);
        assert(p.heater && p.temperature>=150 && p.temperature<=420 && p.duration<=4032);
        assert((uint32_t)(air_next()-t)>=2900 && (uint32_t)(air_next()-t)<=3100);
        r.temp_centi=2340+(i%19);r.rh_centi=4700+(i%30)*5;
        r.gas_ohm=100000+(i%121)*500;
        if(i==7){r.gas=GAS_INVALID;assert(!air_process(r));assert(!air_result().valid);r.gas=GAS_VALID;}
        else{
            if(air_process(r))count++;
            air_result_t result=air_result();
            if(i<3 || i==100 || i==500 || i%5000==0)printf("n=%u IAQx10=%u, acc=%d, rc=%d\n",i,result.iaq10,result.accuracy,result.error);
            if(result.eco2){
                assert(result.eco2_ppm && result.eco2_ppm<=1000000u && result.eco2_accuracy<=3);
                if(result.eco2_accuracy && result.valid && result.run_in && result.stabilized)equivalent++;
            }
            if(result.eco2 && result.tvoc && result.valid && result.eco2_accuracy &&
               result.tvoc_accuracy && result.run_in && result.stabilized){
                int delta=(int)result.eco2_ppm-(int)result.tvoc_ppb;
                if(delta<min_delta)min_delta=delta;
                if(delta>max_delta)max_delta=delta;
                if(paired<3 || i%5000==0)printf("distinct IDs: eCO2=%u ppm (L%u), TVOC=%u ppb (L%u)\n",
                    (unsigned)result.eco2_ppm,result.eco2_accuracy,(unsigned)result.tvoc_ppb,result.tvoc_accuracy);
                paired++;distinct+=delta!=0;
            }
            if(result.has_static){
                static_count++;
                if(result.static_accuracy && result.run_in && result.stabilized)qualified_static++;
                assert(result.static10<=10000000 && result.static_accuracy<=3);
            }
            assert(result.iaq10<=5000 && result.accuracy<=3);
            if(i<3 || i==100 || i==500 || i%5000==0)
                printf("stable=%d run=%d TVOC=%u (%u) compensated gas x1000=%d temp=%d rh=%u\n",
                    result.stabilized,result.run_in,(unsigned)result.tvoc_ppb,result.tvoc_accuracy,result.gas_log,result.temp_centi,result.hum_centi);
            if(result.accuracy>highest_accuracy)highest_accuracy=result.accuracy;
            assert(!air_process(r));
        }
        if(i>=22000)broken=true;
        t=air_next();
    }
    printf("pairs=%u unequal rounded values=%u numerical gap=[%d,%d] (different units)\n",paired,distinct,min_delta,max_delta);
    assert(paired>19000u && distinct>0u && max_delta>min_delta);
    printf("eCO2 qualified=%u\n",equivalent);assert(equivalent>19000u);
    assert(static_count>20000 && qualified_static>19000);
    printf("stationary=%u qualified=%u\n",static_count,qualified_static);
    printf("valid=%u highest_accuracy=%u state_writes=%u\n",count,highest_accuracy,writes);
    assert(count>22900 && highest_accuracy>=2 && writes>=2 && writes<=4);
    assert(air_init() && air_result().restored);
    uid++;
    assert(air_init() && !air_result().restored);
    uid--;
    data[0][16]^=1;data[1][16]^=1;
    assert(air_init() && !air_result().restored);
#ifdef BSEC_LINUX_TEST
    puts("PASS Bosch BSEC IAQ 3.3.0.1 Linux x64, synthetic series, rollover, validity, CRC persistence");
#else
    puts("PASS Bosch BSEC IAQ 3.3.0.1 Cortex-M33F QEMU, synthetic series, rollover, validity, CRC persistence");
#endif
    return 0;
}
