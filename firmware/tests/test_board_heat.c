/* Genuine LP inputs from two paused 3.0.10 sessions in a single boot.
 * No output labels, IAQ state, compensation values or board identity supplied. */
#define main worker_checks
#include "test_monitor.c"
#undef main
static const int32_t samples[][9]={
#include "heat_trace.inc"
};
int main(void)
{
    assert(sizeof(samples)/sizeof(samples[0])==450);
    unsigned first[2]={0},gas[2]={0},count[2]={0},prev=0,pauses=0;
    t=0;assert(monitor_start());
    for(unsigned i=0;i<450;i++){
        const int32_t *v=samples[i];
        unsigned at=v[0];
        if(i && at-prev>25000u){
            monitor_pause();
            t=at-GAS_COOLDOWN_MS;
            monitor_resume_reference();
            assert(!reset_pending && settling.active && scan_heat.active && pauses<2);
#ifdef NOMINAL_HEAT
            scan_heat.active=false;
#endif
            ++pauses;
        }
        t=started=target=at;prev=at;
        assert(air_plan(t,&plan));
        assert((int)plan.temperature==v[7] && (int)plan.duration==v[8]);
        t+=v[1];
        reading_t x={.valid=v[4]>=30000 && v[4]<=110000,.temp_centi=v[2],
            .rh_centi=v[3],.pressure_pa=v[4],.gas_ohm=v[5],.gas=(gas_state_t)v[6]};
        report(x,true);
        env_report_t row;
        assert(monitor_get(&row) && row.serial==i+1 && row.q.error>=0);
        if(row.recovering){
            assert(!row.q.valid && !row.q.tvoc && !row.q.eco2 && !row.q.has_static);
            assert(!row.env.gas_ohm && !row.filtered);
        }
        if(pauses){
            const unsigned j=pauses-1;
            if(row.climate==CLIMATE_OK && !first[j])first[j]=row.serial;
            if(iaq_ready(&row.q) && !gas[j])gas[j]=row.serial;
            if(settling.pcb_correcting)count[j]++;
        }
        /* A separate control firmware uses exactly these input rows. Compare
         * every packet, including validity and display values, on each ABI. */
        printf("G %u %u %u %u %u %u %u %u %u %u %u %u %u\n",i,
          (unsigned)row.q.iaq10,(unsigned)row.q.accuracy,(unsigned)row.q.tvoc_ppb,
          (unsigned)row.q.eco2_ppm,(unsigned)row.q.static10,(unsigned)row.q.tvoc_accuracy,
          (unsigned)row.q.eco2_accuracy,(unsigned)row.q.valid,(unsigned)row.index10,
          (unsigned)row.ppb,(unsigned)row.recovering,(unsigned)row.q.run_in);
    }
    printf("climate=%u,%u gas=%u,%u tail=%u,%u\n",first[0],first[1],gas[0],gas[1],count[0],count[1]);
    assert(pauses==2 && gas[0]==135 && gas[1]==376);
#ifdef NOMINAL_HEAT
    assert(!count[0] && !count[1] && first[0]==128 && first[1]==377);
#else
    assert(count[0]>=25 && count[1]>=25 && first[0]==126 && first[1]==355);
#endif
    return 0;
}
