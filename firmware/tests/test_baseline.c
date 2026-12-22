/* Compare only the public, documented LP tracker input and vendor profiles.
 * The original Bosch binary runs locally. Keep all other scheduled inputs,
 * including climate-only samples, identical. No baseline or flash writes. */
#include "bsec_interface.h"
#include "air_stable.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <stdlib.h>

static int tracker;
static bsec_library_return_t test_step(void *inst,const bsec_input_t *in,
                    uint8_t n,bsec_output_t *out,uint8_t *count)
{
    assert(n && n<8);
    bsec_input_t args[8];
    memcpy(args,in,n*sizeof(*args));
    if(tracker>=0){
        args[n]=(bsec_input_t){.time_stamp=in[0].time_stamp,
            .sensor_id=BSEC_INPUT_DISABLE_BASELINE_TRACKER,.signal=(float)tracker};
        ++n;
    }
    return bsec_do_steps(inst,args,n,out,count);
}
#define bsec_do_steps test_step
#include "air.c"
uint32_t sensors_identity(void){return 0;}
bool baseline_load(unsigned i,void *d,unsigned s){(void)i;(void)d;(void)s;return false;}
bool baseline_save(unsigned i,const void *d,unsigned s){(void)i;(void)d;(void)s;abort();}
int main(int argc,char **argv)
{
    assert(argc==2);
    int mode=atoi(argv[1]);
    assert(mode==-1 || mode==0 || mode==3);
    if(!air_init()){fprintf(stderr,"air init failed %d\n",air_result().error);return 1;}
    unsigned at,h,pa,ohm,gas,c,duration,kind,id=0;
    int temp,added;
    int read;
    while((read=scanf("%u%d%u%u%u%u%u%u%u%d",&at,&temp,&h,&pa,&ohm,&gas,&c,&duration,&kind,&added))==10){
        ++id;
        air_plan_t p;
        if(!air_plan(at,&p)||c!=p.temperature||duration!=p.duration){
            fprintf(stderr,"profile mismatch row %u want %u/%u, was %u/%u\n",id,c,duration,p.temperature,p.duration);
            return 2;
        }
        reading_t r={.temp_centi=temp,.rh_centi=h,.pressure_pa=pa,.gas_ohm=ohm,
                     .gas=(gas_state_t)gas,.valid=pa>=30000 && pa<=110000};
        tracker=mode;
        if(!air_result().control){
            air_heat(added);
            if(kind==1)(void)air_process_climate(r);
            else if(!kind)(void)air_process(r);
            else assert(kind==2);
        }
        air_result_t a=air_result();
        printf("%u,%d,%d,%d,%u,%u,%u,%u,%u,%u,%u,%u,%d,%u\n",id,a.control,a.error,
           (int)iaq_ready(&a),a.iaq10,a.accuracy,a.tvoc_ppb,a.tvoc_accuracy,a.eco2_ppm,
           a.eco2_accuracy,(unsigned)a.static10,a.stabilized,a.temp_centi,a.hum_centi);
    }
    return read==EOF && id?0:1;
}
