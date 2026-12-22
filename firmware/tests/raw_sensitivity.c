/* Digital perturbation after the driver, before BSEC. No exposure, no
 * concentration or odour is represented. Run one sequence per process. */
#include "monitor.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
bool baseline_save(unsigned s,const void *v,unsigned n){(void)s;(void)v;(void)n;return false;}
bool baseline_load(unsigned s,void *v,unsigned n){(void)s;(void)v;(void)n;return false;}
uint32_t sensors_identity(void){return 0;} /* no persistence in the test */
int main(int argc,char **argv){
    if(argc!=5)return 2;
    int start=atoi(argv[1]),length=atoi(argv[2]),pct=atoi(argv[3]),hum=atoi(argv[4]);
    if(start<10||length<0||pct< -80||pct>150||hum<0||hum>2000)return 3;
    odor_watch_t w={0};assert(air_init());
    int32_t v[37];unsigned n=0;
    while(fread(v,sizeof *v,37,stdin)==37){
        air_plan_t p;assert(air_plan(v[1],&p));
        bool hit=(int)n>=start && (int)n<start+length;
        reading_t r={true,GAS_VALID,v[6],v[7]+(hit?hum:0),v[8],
                     (uint32_t)(((int64_t)v[9]*(hit?100+pct:100)+50)/100)};
        assert(v[13]==GAS_VALID && v[10]>0 && v[10]<1023 && r.rh_centi<=10000);
        assert(air_process(r));
        air_result_t q=air_result();
        odor_view_t o=odor_feed(&w,&q);
        printf("%u,%u,%d,%d,%d,%d,%d,%u,%u,%u,%u,%d\n",n++,q.time,
            iaq_ready(&q)?(int)q.iaq10:-1,tvoc_ready(&q)?(int)q.tvoc_ppb:-1,
            (int)q.gas_log,(int)o.delta,(int)o.limit,o.state,(unsigned)o.events,
            (unsigned)p.temperature,(unsigned)p.duration,q.error);
    }
    return ferror(stdin)||!feof(stdin)||n<500?4:0;
}
