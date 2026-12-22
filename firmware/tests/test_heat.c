/* Confirm device-specific heat and RH behavior against the actual library. */
#include "air.h"
#include <assert.h>
#include <stdio.h>
bool baseline_load(unsigned s,void *p,unsigned n){(void)s;(void)p;(void)n;return false;}
bool baseline_save(unsigned s,const void *p,unsigned n){(void)s;(void)p;(void)n;return true;}
uint32_t sensors_identity(void){return 51;}
int main(void)
{
    setbuf(stdout,NULL);
    assert(air_init());
    static const int heat[]={0,150,0,-50,1001};
    uint32_t tick=3000;
    reading_t r={true,GAS_VALID,2300,5000,101300,135000};
    air_result_t a[5];
    for(unsigned i=0;i<5;i++){
        air_heat((int16_t)heat[i]);
        for(unsigned j=0;j<480;j++){
            air_plan_t p={0};
            assert(air_plan(tick,&p));
            (void)air_process(r);
            tick=air_next();
        }
        a[i]=air_result();
        printf("External heat setting %d centiC, compensated T=%d RH=%d, rc=%d\n",heat[i],
            a[i].temp_centi,a[i].hum_centi,a[i].error);
        assert(a[i].temp_ok && a[i].hum_ok && a[i].error>=0);
    }
    assert(a[0].temp_centi-a[1].temp_centi>=149 && a[0].temp_centi-a[1].temp_centi<=151);
    assert(a[0].hum_centi<a[1].hum_centi && a[3].hum_centi<a[0].hum_centi);
    assert(a[0].temp_centi==a[2].temp_centi && a[2].temp_centi==a[4].temp_centi);
    assert(a[3].temp_centi-a[0].temp_centi>=49 && a[3].temp_centi-a[0].temp_centi<=51);
    puts("PASS BSEC external heat input and coupled relative humidity");
}
