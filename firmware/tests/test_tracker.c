/* BSEC 3.3.0.1, public scalar input convention and tracker controls.
 * Runs on the host and emulated M33F only. No actual hardware I/O. */
#include "bsec_interface.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static int option,dimension;
static unsigned changed,ordinary,failed;
static bsec_library_return_t take_step(void *instance,const bsec_input_t *in,
                              uint8_t n,bsec_output_t *out,uint8_t *count)
{
    bsec_input_t q[BSEC_MAX_PHYSICAL_SENSOR];
    assert(n && n<BSEC_MAX_PHYSICAL_SENSOR);
    memcpy(q,in,n*sizeof(*q));
    if(option>=0){
        q[n]=(bsec_input_t){.sensor_id=BSEC_INPUT_DISABLE_BASELINE_TRACKER,
            .signal=(float)option,.time_stamp=q[0].time_stamp};
        ++n;
    }
    for(int i=0;i<n;i++)q[i].signal_dimensions=(unsigned char)dimension;
    int r=bsec_do_steps(instance,q,n,out,count);
    if(r<0){
        assert(option==3 && r==BSEC_E_DOSTEPS_VALUELIMITS);
        ++failed;
    }else if(option==3)++changed;else ++ordinary;
    return r;
}
#define bsec_do_steps take_step
#define main sequence_main
#include "test_history.c"
#undef main
#undef bsec_do_steps
enum { SAMPLES=487, CHUNK=32 };
static air_result_t initial[CHUNK];
static int eq(const air_result_t *x,const air_result_t *y)
{
#define MATCH(k) (x->k==y->k)
    return MATCH(iaq10) && MATCH(accuracy) && MATCH(tvoc_ppb) && MATCH(tvoc_accuracy) &&
      MATCH(static10) && MATCH(static_accuracy) && MATCH(eco2_ppm) && MATCH(eco2_accuracy) &&
      MATCH(temp_centi) && MATCH(hum_centi) && MATCH(valid) && MATCH(stabilized) && MATCH(run_in) &&
      MATCH(comp_ok) && MATCH(gas_log) && MATCH(error) && MATCH(control);
#undef MATCH
}
int main(void)
{
    assert(N(trial)==SAMPLES);
    for(unsigned first=0;first<SAMPLES;first+=CHUNK)
    for(int mode=0;mode<(first+CHUNK>=SAMPLES?8:3);mode++){
        unsigned valid=0,after=0;
        from=changed=ordinary=failed=0;
        dimension=(mode==0?0:1);
        begin();
        for(unsigned j=0;j<SAMPLES && j<first+CHUNK;j++){
            option=mode<=1?-1:mode<=5?mode-2:0;
            if(mode==6 && j>=300)option=3;
            if(mode==7 && j>=300 && j<350)option=3;
            const step_t *x=trial+j;
            air_plan_t p;
            assert(air_plan(x->at,&p) && p.temperature==x->c && p.duration==x->d);
            if(!air_result().control){
                air_heat(x->extra);
                reading_t r={.temp_centi=x->temp,.rh_centi=x->h,.pressure_pa=x->pa,.gas_ohm=x->ohm,
                    .gas=(gas_state_t)x->gas,.valid=x->pa>=30000 && x->pa<=110000};
                if(x->kind)(void)air_process_climate(r);
                else (void)air_process(r);
            }
            if(j>=first){
                if(!mode)initial[j-first]=air;
                if(mode<=2)assert(eq(initial+j-first,&air));
            }
            if(iaq_ready(&air)){++valid;if(j>=350)++after;}
        }
        if(first+CHUNK<SAMPLES)continue;
        printf("mode=%d dimension=%d calls=%u accepted3=%u rangeErrors=%u IAQ=%u late=%u\n",
            mode,dimension,ordinary+changed+failed,changed,failed,valid,after);
        assert(ordinary+changed+failed==485);
        if(mode<=4)assert(!failed && valid>0);
        if(mode>=5)assert(failed+changed);
    }
    puts("PASS explicit scalar shape agrees with current release for all 487 inputs");
    return 0;
}
