/* Pipe a single uninterrupted AQ2 trace through production code.
 * IMU "still" is a counterfactual fixed desk, since AQ2 has no axes. */
#include <assert.h>
#include <stdio.h>
#include "climate.h"
#include "elevation.h"

int main(int argc,char **argv)
{
    (void)argv;
    unsigned serial,time,raw_h,h,p,usable,settle;
    int raw_t,t,fields;
    climate_t env={.startup=argc>1},single={0};
    elevation_t desk,baro;
    height_reset(&desk);height_reset(&baro);
    const int16_t flat[]={0,0,4096,0,0,0};
    while((fields=scanf("%u%u%d%u%u%d%u%u%u",&serial,&time,&raw_t,&raw_h,&p,&t,&h,&usable,&settle))==9){
        reading_t e={.valid=p>=30000 && p<=110000,.pressure_pa=p,
            .temp_centi=(int16_t)raw_t,.rh_centi=(uint16_t)raw_h};
        air_result_t a={.temp_centi=(int16_t)t,.hum_centi=(uint16_t)h,
            .temp_ok=usable,.hum_ok=usable};
        /* Same single-point reject and median, no 27 s return filter. */
        reading_t one=e;
        single.check_tail=single.tail=false;
        if(!(settle&1))(void)climate_observe(&single,&one,&a,time,(settle&2)!=0);
        int state=(settle&1)?CLIMATE_WAIT:climate_observe(&env,&e,&a,time,(settle&2)!=0);
        if(!(settle&1) && e.valid){
            reading_t local=e;
            if(state!=CLIMATE_OK){local.temp_centi=INT16_MIN;local.rh_centi=0;}
            for(int i=20;i>=0;i--)height_axes(&desk,flat,time-42u*i);
            assert(desk.imu_mode==IMU_STILL);
            assert(height_sample(&desk,local,time,serial));
            assert(height_sample(&baro,local,time,serial));
        }
        printf("%u %d %d %u %u %d %d %u %u %u %d %u\n",serial,state,
            (int)e.temp_centi,(unsigned)e.rh_centi,(unsigned)e.pressure_pa,
            (int)desk.height10,(int)baro.height10,desk.suspect,baro.suspect,
            state==CLIMATE_OK && env.tail,(int)one.temp_centi,(unsigned)one.rh_centi);
    }
    assert(fields==EOF);
    return 0;
}
