/* Reuse the production LP owner and the existing hardware doubles. Replay
 * only physical readings. No recorded IAQ or algorithm state is supplied. */
#define main synthetic_monitor_tests
#include "test_monitor.c"
#undef main

int main(int argc,char **argv)
{
    bool no_heat=argc==2 && !strcmp(argv[1],"control");
    bool fixture=argc==2 && !strcmp(argv[1],"fixture");
    bool nominal=argc==2 && !strcmp(argv[1],"nominal");
    bool panel=argc==2 && !strcmp(argv[1],"panel");
    assert(argc==1 || no_heat || fixture || nominal || panel);
    unsigned at,ms,rh,pa,ohm,gas,c,duration,rows=0,prev=0,first=0,gate=0;
    unsigned pairs=0,drops=0,restarts=0,released=0;
    int temp;
    t=0;assert(monitor_start());
    while(scanf("%u%u%d%u%u%u%u%u%u",&at,&ms,&temp,&rh,&pa,&ohm,&gas,&c,&duration)==9){
        if(rows && at-prev>25000u){
            assert(duration==100 && at-prev>=GAS_COOLDOWN_MS);
            monitor_pause();
            t=at-GAS_COOLDOWN_MS;
            monitor_resume_reference();
            assert(!reset_pending && settling.active);
            if(no_heat)settling.expected_heat=0;
            if(nominal)scan_heat.active=false;
            ++restarts;
        }
        t=started=target=at;prev=at;
        assert(air_plan(t,&plan));
        assert(plan.temperature==c && plan.duration==duration);
        t+=ms;
        reading_t x={.valid=pa>=30000 && pa<=110000,.temp_centi=temp,
            .rh_centi=rh,.pressure_pa=pa,.gas_ohm=ohm,.gas=(gas_state_t)gas};
        bool in_return=settling.active;
        report(x,true);
        env_report_t v;
        assert(monitor_get(&v) && v.serial==++rows);
        if(v.recovering){
            assert(!v.q.valid && !v.q.tvoc && !v.q.eco2 && !v.q.has_static &&
                   !v.env.gas_ohm && v.env.gas==GAS_COOLING && !v.filtered);
            if(v.climate==CLIMATE_OK){
                if(!first)first=rows;
                ++pairs;
                assert(climate_without_gas(&v) && v.q.temp_ok && v.q.hum_ok);
                assert(settling.climate_open && settling.heat_checked && settling.expected_heat);
            }else drops++;
        }
        if(!v.recovering && in_return){
            if(!gate)gate=rows;
            if(iaq_ready(&v.q))released++;
        }
        if(panel){
            if(iaq_ready(&v.q)){
                assert(v.q.hum_ok && v.q.temp_ok && x.valid && x.gas==GAS_VALID);
                printf("%u,%u,%u,%u,%u,%u,%d,%u,%u,%u,%u,%u,%u\n",
                    rows,at,(unsigned)x.gas_ohm,v.q.iaq10,(unsigned)v.q.tvoc_ppb,v.q.tvoc_accuracy,
                    v.q.temp_centi,v.q.hum_centi,v.resumed_reference,v.mature_return,v.index10,(unsigned)v.ppb,v.post_scan);
            }
        }else if(!fixture)
            printf("%u,%u,%u,%d,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%d,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
                rows,at,v.climate,v.env.temp_centi,v.env.rh_centi,v.recovering,v.q.valid,v.q.accuracy,
                iaq_ready(&v.q),v.q.iaq10,v.q.tvoc_ppb,v.q.eco2_ppm,v.q.static10,v.q.tvoc_accuracy,v.q.eco2_accuracy,
                v.q.static_accuracy,v.q.gas_log,v.q.error,v.index10,v.ppb,v.post_scan,settling.expected_heat,
                settling.omitted_heat,settling.climate_pairs,settling.climate_open,
                scan_heat.step,scan_heat.reason,settling.pcb_correcting,scan_heat.active);
    }
    assert(feof(stdin) && rows && restarts);
    if(fixture){
        printf("Field replay %u rows, first climate %u, first gas %u, partial %u, waiting %u, qualified %u\n",
               rows,first,gate,pairs,drops,released);
        assert(rows==184 && restarts==1 && first==109 && gate==129 && pairs==20 && released==1);
        puts("PASS field recovery, exact scheduled heater, real LP inputs, qualified climate before gas, no partial IAQ");
    }
    return 0;
}
