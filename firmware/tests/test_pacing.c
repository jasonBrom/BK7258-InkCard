/* BSEC integration test. The clock, sensor inputs and Flash are simulated.
 * Compile with CHECK_OLD only for a reproducible 2.0.1 comparison. */
#include "air.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
static unsigned char storage[2][512];
static unsigned size[2],writes,n,failures;
static uint32_t stamp=28000,prior,shortest=UINT32_MAX;
static bool corrupt;
bool baseline_save(unsigned slot,const void *buf,unsigned len){
    assert(slot<2 && len<=sizeof storage[0]);
    if(writes){
        uint32_t gap=stamp-prior;
        if(gap<shortest)shortest=gap;
#ifndef CHECK_OLD
        assert(gap>=21600000u);
#endif
    }
    prior=stamp;writes++;
    memcpy(storage[slot],buf,len);size[slot]=len;
    if(corrupt){storage[slot][8]^=1;failures++;}
    return true;
}
bool baseline_load(unsigned slot,void *dest,unsigned len){
    if(slot>=2 || size[slot]!=len)return false;
    memcpy(dest,storage[slot],len);
    return true;
}
uint32_t sensors_identity(void){return 1234;}
static void feed(unsigned limit){
    for(unsigned i=0;i<limit;i++,n++){
        air_plan_t p;assert(air_plan(stamp,&p));
        reading_t r={true,GAS_VALID,2340+(int)(n%19),4700+(n%30)*5,101300,100000+(n%121)*500};
        assert(air_process(r));
        stamp=air_next();
    }
}
static void after_scan(unsigned repeats){
    for(unsigned j=0;j<repeats;j++){
        stamp+=55000;
        assert(air_init() && air_result().restored);
        feed(700);
    }
}
int main(void){
    setbuf(stdout,NULL);
    assert(air_init());feed(9000);assert(writes==2);
    unsigned before=writes;
    after_scan(5);
    printf("LP=9000 scans=5 pause_s=55 samples_per_resume=700 before=%u after=%u extra=%u shortest_ms=%lu\n",
            before,writes,writes-before,(unsigned long)shortest);
#ifdef CHECK_OLD
    assert(writes==before+5);
    puts("REPRODUCED 2.0.1 early writes after 6 h uptime");
#else
    assert(writes==before);
    /* A failed readback must not spin, even if LP is reinitialized. */
    corrupt=true;feed(3300);assert(failures==1 && air_result().save_errors==1);
    assert(writes==before+1);after_scan(5);assert(writes==before+1);
    corrupt=false;feed(4000);assert(writes==before+2 && failures==1);
    assert(air_init() && air_result().restored);
    printf("PASS retained 6 h write pacing, bad-slot recovery, later save and reload, attempts=%u min_ms=%lu\n",
           writes,(unsigned long)shortest);
#endif
    return 0;
}
