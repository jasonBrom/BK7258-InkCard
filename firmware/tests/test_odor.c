/* Deterministic LP change detector. No named gas labels here. */
#include "monitor.h"
#include <assert.h>
#include <stdio.h>
#include <limits.h>

static odor_watch_t w;
static air_result_t q;
static odor_view_t next(int gas,int h,int temp)
{
    q.time+=3000;
    q.gas_log=gas;q.hum_centi=h;q.temp_centi=temp;
    return odor_feed(&w,&q);
}
static odor_view_t block(int gas,int h)
{
    odor_view_t v;
    for(int i=0;i<ODOR_WINDOW;i++)v=next(gas,h,2300);
    return v;
}
static void baseline(int ref)
{
    for(int i=0;i<ODOR_WARMUP;i++)assert(block(ref,5000).state==ODOR_LEARN);
    assert(block(ref,5000).state==ODOR_BACKGROUND);
}
int main(void)
{
    q=(air_result_t){.time=UINT32_MAX-28000,.comp_ok=true,.temp_ok=true,.hum_ok=true,
        .valid=true,.stabilized=true,.tvoc=true,.tvoc_accuracy=3,.iaq10=500};
    assert(!iaq_ready(&q) && !tvoc_ready(&q));
    q.accuracy=3; assert(!iaq_ready(&q)); q.run_in=true;
    assert(iaq_ready(&q) && tvoc_ready(&q));q.tvoc_accuracy=0;assert(!tvoc_ready(&q));
    q.error=-1;assert(!iaq_ready(&q));q.error=0;
    baseline(5000);
    for(int i=0;i<5;i++)assert(next(i==2?3200:5000,5000,2300).state==ODOR_BACKGROUND);
    assert(block(4800,5000).state==ODOR_TRANSIENT);
    assert(block(4900,5000).state==ODOR_DROP);
    for(int i=0;i<240;i++){
        odor_view_t v=block(4800,5000);
        assert(v.state==ODOR_DROP && v.events==1 && v.reference==5000 && v.duration_s==(unsigned)(i+1)*15);
    }
    for(int i=0;i<2;i++)assert(block(4985,5000).state==ODOR_DROP);
    assert(block(4985,5000).state==ODOR_RECOVER);
    for(int i=0;i<5;i++)block(5000,5000);
    assert(block(5040,5000).state==ODOR_BACKGROUND);
    assert(block(5140,5000).state==ODOR_TRANSIENT);
    assert(block(5130,5000).state==ODOR_UP);
    assert(block(4750,5750).state==ODOR_CLIMATE);
    for(int i=0;i<7;i++)assert(block(4740,5750).state==ODOR_CLIMATE);
    assert(w.view.events==2);
    q.valid=false;assert(next(4850,5700,2300).state==ODOR_WAIT);
    q.valid=true;
    q.time+=95000;
    baseline(4900);
    assert(w.view.events==2 && w.view.reference==4900);
    for(int i=0;i<3000;i++){
        odor_view_t v=block(4900+i/40+(i*13%9)-4,5000+i%110);
        assert(v.state==ODOR_BACKGROUND && v.events==2);
    }
    assert(odor_feed(&w,&q).events==2);
    assert(next(999,5000,2300).state==ODOR_WAIT);
    puts("PASS LP relative odour: 10 min warm-up, rollover, IAQ/TVOC gating, outlier, both directions, 1 h event hold, hysteresis, climate, outage and drift");
}
