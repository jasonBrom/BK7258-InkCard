#include "air_stable.h"
#include <assert.h>
#include <stdio.h>
static unsigned feed(air_filter_t *f,uint32_t t,unsigned index,unsigned ppb)
{
    env_report_t e={.q={.valid=true,.time=t,.stabilized=true,.run_in=true,.accuracy=2,.tvoc=true,
        .tvoc_accuracy=1,.iaq10=(uint16_t)index,.tvoc_ppb=ppb}};
    air_filter(f,&e);
    assert(e.filtered && e.q.iaq10==index && e.q.tvoc_ppb==ppb);
    assert(display_tvoc(&e)<=10000000);
    return display_iaq(&e);
}
static void check_cadence(air_filter_t start,env_report_t s)
{
    for(unsigned scenario=0;scenario<14;scenario++){
        air_filter_t f=start;
        env_report_t e=s;
        e.q.time+=83000u;
        e.q.tvoc=true;e.q.tvoc_accuracy=3;
        e.q.tvoc_ppb=1500;e.q.iaq10=2810;
        e.resumed_reference=true;
        for(unsigned n=0;n<=40;n++,e.q.time+=3000u){
            e.env.gas_ohm=scenario==7?47100:scenario==1?43200:43200-45*n;
            if(n==0 && scenario==8)e.resumed_reference=false;
            if(n==4){
                switch(scenario){
                    case 2:e.q.iaq10=3900;break;
                    case 3:e.q.iaq10=2190;break;
                    case 4:e.q.hum_centi+=280;break;
                    case 5:e.q.temp_centi-=91;break;
                    case 6:e.env.gas_ohm=47000;break;
                    case 9:e.q.time+=14000;break;
                    case 10:e.env.gas_ohm=40000;break;
                    case 11:e.q.temp_ok=false;break;
                    case 12:e.q.tvoc_ppb=10000000;break;
                    case 13:e.q.tvoc_ppb=0;break;
                }
            }
            air_filter_t plain=f;
            plain.ease=false;
            env_report_t ref=e;
            ref.resumed_reference=false;
            air_filter(&plain,&ref);
            air_filter(&f,&e);
            assert(e.index10>=ref.index10 && e.ppb>=ref.ppb);
            assert(e.filtered && e.post_scan==f.ease);
            if(n==0)assert(e.post_scan==(scenario!=7 && scenario!=8));
            if(n==5 && scenario==2)assert(e.index10>3500 && e.index10==ref.index10);
            if(n==5 && scenario==12)assert(e.ppb==ref.ppb && e.ppb>3000000);
            if(n>=6 && scenario>=2 && scenario<=11)assert(!e.post_scan);
            if(n==8 && scenario==0)assert(e.post_scan && e.index10>=2950 && e.index10<3010);
            if(scenario==1 && n>=16)assert(!e.post_scan);
            if(n>=31)assert(!e.post_scan);
            e.resumed_reference=false;
        }
        if(scenario<=1)assert(e.index10>=2810 && e.index10<2820);
    }
    air_filter_t f={0};
    uint32_t t=UINT32_MAX-200000;
    for(int j=0;j<60;j++)feed(&f,t+=3000,4101,10000000);
    for(int j=0;j<90;j++)feed(&f,t+=3000,4100,9999999);
    assert(f.filtered==4100 && f.ppb==9999999);
    for(int j=0;j<90;j++)feed(&f,t+=3000,4101,10000000);
    assert(f.filtered==4101 && f.ppb==10000000);
    puts("PASS 14 LP transfer profiles, 93 s bound, early release, ventilation steps, range limits, 1 LSB convergence");
}
/* Dense sweep across both knees. Real clean-air steps are simulated
 * with flat gas after the initial overshoot. Keep the first 6 s smooth
 * across adjacent input tenths, without delaying the worsening branch. */
static void check_knees(air_filter_t base,env_report_t obs)
{
    uint32_t prior[3]={0};
    unsigned slowest=0,largest=0;
    for(unsigned fall=0;fall<=1500;fall++){
        air_filter_t f=base;
        env_report_t e=obs;
        uint32_t prev=base.filtered;
        e.env.gas_ohm=43460;
        e.q.time+=107000;
        e.q.iaq10=(uint16_t)(base.filtered-fall);
        unsigned settle=UINT32_MAX;
        for(unsigned i=0;i<=36;i++,e.q.time+=3000){
            e.resumed_reference=i==0;
            air_filter(&f,&e);
            assert(e.index10<=prev && e.index10>=e.q.iaq10);
            prev=e.index10;
            if(i<3){
                unsigned d=prev>prior[i]?prev-prior[i]:prior[i]-prev;
                if(fall && d>largest)largest=d;
                prior[i]=prev;
            }
            if(settle==UINT32_MAX && e.index10<=e.q.iaq10+(fall>=100?fall/10:10))settle=i*3;
            if(i>=16)assert(!e.post_scan);
        }
        assert(settle<=75 && (fall<550 || settle<=24));
        if(settle>slowest)slowest=settle;
    }
    assert(largest<=10u);
    printf("PASS 1501 clean steps, largest 6 s cross-step difference %u/10, slowest within 10%% or one point %u s\n",largest,slowest);
    for(unsigned rise=1;rise<=1900;rise++){
        air_filter_t f=base,plain=base;
        env_report_t e=obs;
        e.env.gas_ohm=43460;
        e.q.time+=107000;
        e.q.iaq10=(uint16_t)(base.filtered+rise);
        for(unsigned i=0;i<=32;i++,e.q.time+=3000){
            e.resumed_reference=i==0;
            env_report_t normal=e;
            normal.resumed_reference=false;
            air_filter(&plain,&normal);
            air_filter(&f,&e);
            assert(e.index10==normal.index10 && f.iq8==plain.iq8);
        }
    }
    puts("PASS 1900 worsening steps, bit-identical to normal LP after equal gaps");
}
int main(void)
{
    air_filter_t f={0};
    uint32_t t=UINT32_MAX-3000;
    for(unsigned i=0;i<12;i++)assert(feed(&f,t+=3000,810,311)==810);
    assert(feed(&f,t+=3000,4310,10000000)==810);
    assert(feed(&f,t+=3000,810,311)==810);
    assert(feed(&f,t+=3000,810,311)==810);
    assert(feed(&f,t+=3000,2810,850)==810);
    unsigned step=feed(&f,t+=3000,2810,850);assert(step>2000 && step<2810);
    for(unsigned i=0;i<4;i++)step=feed(&f,t+=3000,2810,850);
    assert(step>=2750);
    assert(feed(&f,t+=80000,160,100)==step);
    assert(feed(&f,t+=300000,440,20)==440);
    env_report_t bad={0};
    air_filter(&f,&bad);
    assert(!bad.filtered && !iaq_ready(&bad.q));
    t=UINT32_MAX-4500;
    recovery_t g={.active=true,.start=t,.before=45000};
    reading_t e={.valid=true,.gas=GAS_VALID};
    for(int i=0;i<29;i++){
        e.gas_ohm=i<17?71000-i*1500:44900+(i%2)*30;
        bool wait=air_recovering(&g,t+3000u*i,e);
        if(i<19)assert(wait);
        if(i>=23)assert(!wait);
    }
    g=(recovery_t){.active=true,.start=t,.before=45000};
    e.gas_ohm=31000;
    for(unsigned i=0;i<6;i++)assert(air_recovering(&g,t+i*3000,e)==(i<5));
    g=(recovery_t){.active=true,.start=t};e.gas=GAS_EDGE;
    assert(air_recovering(&g,t+72000,e) && !air_recovering(&g,t+75000,e));
    /* An overshoot that is still returning through the 75 second
     * boundary gets at most 30 s more. No more than 105 s total. */
    g=(recovery_t){.active=true,.start=t,.before=50000};
    e.gas=GAS_VALID;
    for(unsigned i=0;i<=35;i++){
        e.gas_ohm=59000-i*155u;
        assert(air_recovering(&g,t+i*3000,e)==(i<35));
    }
    g=(recovery_t){.active=true,.start=t,.before=50000};
    for(unsigned i=0;i<=8;i++){
        e.gas_ohm=55000;
        assert(air_recovering(&g,t+i*3000,e)==(i<8));
    }
    climate_t room={.count=23,.temp=2100,.rh=4800,.last=t-85000u,.last_pa=101200};
    air_result_t c={.temp_ok=true,.hum_ok=true,.temp_centi=2110,.hum_centi=4750};
    g=(recovery_t){.active=true,.start=t,.before=50000};
    e=(reading_t){true,GAS_VALID,2121,4720,101203,53500};
    assert(!air_climate_open(&g,&room,e,&c,t+39000));
    for(unsigned i=0;i<=2;i++)assert(air_climate_open(&g,&room,e,&c,t+42000+i*3000)==(i==2));
    room.switched=true;assert(!air_climate_open(&g,&room,e,&c,t+51000));
    room.switched=false;c.temp_centi=2131;
    for(unsigned i=0;i<=5;i++)assert(!air_climate_open(&g,&room,e,&c,t+54000+i*3000));
    puts("PASS retained LP 105 s tail bound, genuine step, separate T/RH, power veto and clock rollover");
    /* Offset is learned on this hardware only. Reject cold boot, a trim
     * change, power switch, stale observation and duplicate compensation. */
    air_plan_t p={.temperature=320,.duration=100,.heater=true};
    room.switched=false;room.ramping=false;
    lp_heat_t lh={0};e=(reading_t){true,GAS_VALID,2311,4600,101203,55000};
    c=(air_result_t){.valid=true,.temp_ok=true,.hum_ok=true,.accuracy=2,
        .stabilized=true,.run_in=true,.temp_centi=2200,.hum_centi=4920};
    for(unsigned j=0;j<5;j++){
        lp_heat_observe(&lh,&room,e,&c,p,100,t+3000*j);
        assert(lp_heat_before(&lh,t+3000*j)==(j==4?11u:0u));
    }
    assert(!lp_heat_before(&lh,t+17000u));
    g=(recovery_t){.expected_heat=11};
    assert(lp_heat_input(&g,&lh,&room,p,100)==100);
    lp_heat_check(&g,e,&c,100);assert(g.heat_checked && !g.omitted_heat && g.expected_heat==11);
    g=(recovery_t){.expected_heat=11};c.temp_centi=2211;
    lp_heat_check(&g,e,&c,100);assert(g.omitted_heat==11);
    assert(lp_heat_input(&g,&lh,&room,p,100)==111);
    c.temp_centi=2200;lp_heat_check(&g,e,&c,111);
    assert(g.omitted_heat==11 && lp_heat_input(&g,&lh,&room,p,110)==110 && !g.expected_heat);
    g=(recovery_t){.expected_heat=11,.omitted_heat=11};room.usb=!lh.usb;
    assert(lp_heat_input(&g,&lh,&room,p,100)==100 && !g.expected_heat && !g.omitted_heat);
    puts("PASS 5-pair LP heat observation, trim independence, no duplicate heat and power veto");
    air_filter_t base={0};
    env_report_t obs={.q={.valid=true,.stabilized=true,.run_in=true,.accuracy=2,
        .temp_ok=true,.hum_ok=true,.temp_centi=2230,.hum_centi=5200,.iaq10=3010,.time=UINT32_MAX-80000u},
        .env={.valid=true,.gas=GAS_VALID,.gas_ohm=41000}};
    for(int i=0;i<8;i++){air_filter(&base,&obs);obs.q.time+=3000u;}
    assert(!base.ease && obs.index10==3010);
    check_cadence(base,obs);
    check_knees(base,obs);
    {
        air_filter_t late=base,normal=base;
        env_report_t a=obs;
        a.q.time+=160000u;a.q.iaq10=2950;a.env.gas_ohm=42230;
        for(unsigned j=0;j<6;j++,a.q.time+=3000u){
            a.resumed_reference=j==0;a.mature_return=j==0;
            if(j>1)a.env.gas_ohm=41220;
            env_report_t b=a;b.mature_return=false;
            air_filter(&late,&a);air_filter(&normal,&b);
            if(j<4)assert(a.post_scan && b.post_scan && a.index10==b.index10);
            if(j==5)assert(!a.post_scan && b.post_scan && a.index10<b.index10 && a.index10>=a.q.iaq10);
        }
        puts("PASS long LP gate, small residual and normal resistance release display gain early");
    }
    for(int i=0;i<6;i++){
        air_filter_t test=base;
        env_report_t sample=obs;
        sample.resumed_reference=i!=1;
        sample.q.iaq10=i==4?4200:2460;sample.q.time+=110000u;
        sample.env.gas_ohm=i==2?40700:i==5?48000:43100;
        if(i==3)sample.q.hum_centi+=310;
        air_filter(&test,&sample);
        assert(test.ease==(i==0 || i==4) && sample.index10==3010);
        unsigned first=0;
        for(int j=0;j<18;j++){
            sample.q.time+=3000;sample.resumed_reference=false;
            air_filter(&test,&sample);
            if(!j)first=sample.index10;
        }
        assert(!test.ease);
        if(i==0)assert(first>=2850 && first<2900 && sample.index10<2500);
        else if(i==4)assert(first>3700 && sample.index10>4150);
        else assert(first<2900);
    }
    puts("PASS post-scan IAQ: bounded step down, no slower step up, rollover, humidity escape and unrelated loss");
    puts("PASS thermal recovery, early sustained drop, invalid, rollover, isolated rejection, sustained step, stale reset, raw preservation");
}
