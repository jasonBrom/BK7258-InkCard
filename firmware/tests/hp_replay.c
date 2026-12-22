/* Feed actual BME690 FIFO fields, including all substeps, into production logic. */
#include "hp354.h"
#include "badge_core.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <stdlib.h>
int main(int argc,char **argv) {
    hp_run_t run;
    assert(hp_start(&run,1,1,1,0));
    uint32_t data[13];
    unsigned fields=0, endpoints=0, edges=0, heater=0, wraps=0, crc_ok=0,pre=0;
    while(scanf("%u",data)==1){
        for(unsigned i=1;i<13;i++){long long v;assert(scanf("%lld",&v)==1);data[i]=(unsigned)v;}
        hp_sample_t p={.ms=data[0],.step=data[2],.meas=data[3],.temp=(int16_t)data[4],
            .rh=data[5],.pa=data[6],.ohms=data[7],.adc=data[8],.range=data[9],
            .flags=data[10],.valid=data[11]};
        unsigned filled=run.filled,cycle=run.cycle;
        bool complete=hp_accept(&run,p);
        if(fields && p.meas<pre)wraps++;
        pre=p.meas;fields++;
        if(!(p.flags&32)){
            assert(!complete && run.filled==filled && run.cycle==cycle);
            continue;
        }
        endpoints++;
        if(p.adc==0||p.adc==1023)edges++;
        if(!(p.flags&16))heater++;
        if(complete){
            assert(run.p[0].step==0 && run.p[9].step==9 && run.feed.completed==run.cycle);
            uint8_t bytes[10][20];
            for(unsigned i=0;i<10;i++){
                assert(run.p[i].valid && run.p[i].step==i && hp_read(&run.feed,i+1,bytes[i]));
                if(i)assert((uint8_t)(run.p[i].meas-run.p[i-1].meas)==hp_multiplier[i]);
            }
            assert(badge_crc32(bytes,sizeof bytes)==run.feed.crc);
            if(data[12])assert(data[12]==run.feed.crc);
            crc_ok++;
        }else assert(!data[12]);
    }
    printf("fields=%u endpoints=%u ignored=%u edges=%u heat_unstable=%u seq_wraps=%u cycles=%u accepted=%u dropped=%u pending_steps=%u CRC=%u\n",
           fields,endpoints,fields-endpoints,edges,heater,wraps,run.cycle,run.accepted,run.dropped,run.filled,crc_ok);
    unsigned total=0;
    for(unsigned i=0;i<HP_REASONS;i++)total+=run.reasons[i];
    assert(total==run.dropped);
    printf("exclusions missing=%u unstable=%u adc_edge=%u physics=%u timing=%u\n",
           run.reasons[0],run.reasons[1],run.reasons[2],run.reasons[3],run.reasons[4]);
    assert(run.accepted==crc_ok && run.accepted>0);
    assert(run.cycle==run.accepted+run.dropped+(run.filled!=0));
    if(argc>1)assert(run.accepted==(unsigned)atoi(argv[1]));
    return 0;
}
