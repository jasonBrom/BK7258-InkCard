#include "gas_quality.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    uint32_t med=0;
    assert(!gas_adc_inside(0) && !gas_adc_inside(1023) && !gas_adc_inside(1024));
    assert(gas_adc_inside(1) && gas_adc_inside(1022));
    assert(gas_consistent(100000,100000,104999,&med) && med==100000);
    assert(!gas_consistent(105000,100000,100000,&med));
    assert(!gas_consistent(0,0,0,&med));
    assert(!gas_consistent(110000000,109999999,1,&med));
    assert(gas_consistent(109999999,110000000,109999999,&med));
    reading_t rows[248];
    unsigned heating=0,edge=0,usable=0;
    for(unsigned i=0;i<248;i++){
        unsigned n,flags,hi,lo,ohm,temp,rh,pa;
        assert(scanf("%u%u%u%u%u%u%u%u",&n,&flags,&hi,&lo,&ohm,&temp,&rh,&pa)==8 && n==i+1);
        unsigned raw=hi*4+(lo>>6);
        gas_state_t g=gas_state(flags&128,flags&16,flags&32);
        if(g==GAS_VALID && !gas_adc_inside(raw))g=GAS_EDGE;
        if(g==GAS_HEATING)heating++;
        if(g==GAS_VALID)usable++;
        if(g==GAS_EDGE){edge++;assert(raw==1023 && ohm==5684 && i>=1 && i<=5);}
        rows[i]=(reading_t){true,g,(int32_t)temp,rh,pa,g==GAS_VALID?ohm:0};
    }
    assert(heating==3 && edge==5 && usable==240);
    gas_batch_t b={0};
    for(int i=0;i<12;i++)assert(!gas_collect(&b,rows[i]));
    assert(b.edges==5 && b.result.gas==GAS_HEATING && !b.result.gas_ohm);
    assert(b.result.temp_centi==2228 && b.result.rh_centi==5774 && b.result.pressure_pa==101696);
    b=(gas_batch_t){0};
    for(unsigned i=228;i<234;i++)assert(!gas_collect(&b,rows[i]));
    assert(gas_collect(&b,rows[234]) && b.tries==7 && b.result.gas_ohm==62637);
    assert(b.result.temp_centi==rows[228].temp_centi);
    for(unsigned i=0;i<3;i++){
        unsigned start=(unsigned[]){12,156,212}[i];
        unsigned passed=0;
        for(int t=0;t<4;t++){
            reading_t *r=&rows[start+t];
            passed+=gas_consistent(r[4].gas_ohm,r[8].gas_ohm,r[12].gas_ohm,&med);
        }
        assert(passed==(i==1?4u:0u));
    }
    b=(gas_batch_t){0};
    for(unsigned i=1;i<=GAS_AIR_LIMIT;i++)assert(gas_collect(&b,rows[2])==(i==GAS_AIR_LIMIT));
    assert(b.result.valid && b.result.gas==GAS_INVALID && !b.result.gas_ohm);
    b=(gas_batch_t){0};
    for(int i=0;i<3;i++)assert(gas_collect(&b,(reading_t){0})==(i==2));
    assert(!b.result.valid && !b.result.gas_ohm);
    b=(gas_batch_t){0};
    for(int i=0;i<2;i++)assert(!gas_collect(&b,rows[247]));
    assert(!gas_collect(&b,rows[2]) && !b.run);
    for(int i=0;i<3;i++)assert(gas_collect(&b,rows[247])==(i==2));
    puts("PASS 248 register frames: 3 warming, 5 ADC edge, 240 candidates. Cold/late 4-point sweeps held, conditioned sweep accepted. Steady series locks at 7, median 62637 ohm. Timeout, outage and interrupted windows OK.");
}
