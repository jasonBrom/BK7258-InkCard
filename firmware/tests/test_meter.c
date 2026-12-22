#include "mic_meter.h"
#include <stdio.h>
#include <assert.h>
int main(void){
    mic_meter_t m={.phase=MIC_BASE};
    int16_t f[320];
    for(unsigned i=0;i<320;i++)f[i]=100+(i%2?5:-5);
    for(int j=0;j<100;j++)mic_frame(&m,f,320);
    m.phase=mic_phase_end(&m);
    assert(m.phase==MIC_SPEAK && m.floor==5 && m.count==0);
    for(unsigned j=0;j<200;j++)mic_frame(&m,f,320);
    assert(!m.strong && mic_phase_end(&m)==MIC_ERROR);
    for(unsigned i=0;i<320;i++)f[i]=(i%2?300:-300);
    for(unsigned j=0;j<100;j++)mic_frame(&m,f,320);
    assert(m.strong==100 && m.peak==300 && !m.clipped);
    f[0]=-32768;mic_frame(&m,f,320);assert(m.clipped==1);
    m.phase=mic_phase_end(&m);
    assert(m.phase==MIC_DONE && !mic_active(&m));
    puts("PASS local mic meter: baseline, DC removal, weak frames, dropout, strong frames, clipping");
}
