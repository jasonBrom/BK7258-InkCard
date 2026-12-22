/* The shape checks are independent of the BSEC library. No ambient
 * value is assumed in production. These test profiles and faults are artificial. */
#include "scan_heat.h"
#include <assert.h>
#include <stdio.h>
static unsigned run(unsigned scenario,int t0,int h0,int setting)
{
    lp_heat_t lp={.last=500u,.setting=setting,.count=5,.delta=11,.usb=true,
        .stable=5,.raw_t=t0,.raw_h=h0,.pressure=102000};
    climate_t c={.usb=true};
    recovery_t g={.expected_heat=11,.heat_checked=true,.active=true,.before=55000,
        .start=UINT32_MAX-37500};
    air_plan_t p={.heater=true,.duration=100,.temperature=320};
    if(scenario==10)lp.stable=4;
    if(scenario==11)g.before=0;
    if(scenario==25)lp.usb=c.usb=false;
    scan_heat_t s;
    scan_heat_begin(&s,&lp,&g,scenario==12?98000:scenario==13?9000:42000);
    unsigned hits=0;
    int prior=34;
    for(unsigned j=0;j<45;j++){
        const int d[]={72,65,59,54,49,44,40,36};
        int heat=j<8?d[j]:(int)roundf(33.f*expf(-(float)(j-8)*.10f));
        reading_t r={.valid=true,.gas=GAS_VALID,.temp_centi=t0+heat,
            .rh_centi=h0-(int)((int64_t)heat*h0*6/10000),.pressure_pa=102000,.gas_ohm=54000};
        int set=setting;
        uint32_t when=g.start+3000*j;
        if(j==5 && scenario==1)r.temp_centi+=9;
        if(j==0 && scenario==2)r.temp_centi=t0+150;
        if(j==7 && scenario==3)r.pressure_pa+=19;
        if(j==8 && scenario==4)g.heat_checked=false;
        if(j==2 && scenario==5)r.valid=false;
        if(j==8 && scenario==6)when+=3000;
        if(j==8 && scenario==7)p.temperature=300;
        if(j==6 && scenario==8)c.switched=true;
        if(j==8 && scenario==9)set++;
        if(j==14 && scenario==14)r.rh_centi+=1600;
        if(j==14 && scenario==15)r.temp_centi-=125;
        if(j==14 && scenario==16)c.usb=false;
        if(j==14 && scenario==17)r.pressure_pa-=60;
        if(j==14 && scenario==18)c.ramping=true;
        if(j==14 && scenario==19)p.heater=false;
        if(j==14 && scenario==20)r.rh_centi=10000;
        if(j==14 && scenario==21)g.expected_heat=0;
        if(j==14 && scenario==22)r.rh_centi=s.prev_h-61;
        if(j==14 && scenario==23)r.temp_centi=s.prev_t+9;
        if(j==14 && scenario==24)set+=100;
        int v=scan_heat_extra(&s,&g,&c,p,set,set+11,r,when);
        assert(v>=0 && v<=33 && v+set+11<=1000);
        if(j<8 || j>=39)assert(!v);
        if(j>=8){assert(v<=prior);prior=v;}
        if(v)++hits;
        if(!scenario && setting<955 && j==8)assert(v==33);
    }
    assert(!s.active);
    return hits;
}
int main(void)
{
    for(int temp=-1000;temp<=3500;temp+=1500)
      for(int h=3000;h<=8500;h+=500){
        assert(run(0,temp,h,0)>25);
        assert(run(0,temp,h,-300)>25);
        assert(run(0,temp,h,960)==0);
        assert(run(25,temp,h,0)==0);
        for(int i=1;i<=13;i++)assert(run(i,temp,h,0)==0);
        for(int i=14;i<=24;i++){
            unsigned n=run(i,temp,h,0);
            if(n!=6)fprintf(stderr,"case=%d t=%d h=%d hits=%u\n",i,temp,h,n);
            assert(n==6);
        }
      }
    puts("PASS measured thermal tail, 25 veto scenarios, 0.33 C bound, no stale retry, USB/BAT, pressure, humidity and rollover");
    return 0;
}
