#include "elevation.h"
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <assert.h>
static reading_t r={.valid=true,.temp_centi=2220,.rh_centi=6100,.pressure_pa=101325};
static void still(elevation_t *z,uint32_t t,unsigned axis)
{
    int16_t a[6]={0,0,0,3,0,-4};
    a[axis%3]=axis>2?-4096:4096;
    for(int i=0;i<71;i++)height_axes(z,a,t-70*42u+i*42u);
}
static void fix_check(void)
{
    elevation_t z;
    height_reset(&z);
    unsigned id=0;
    uint32_t t=UINT32_MAX-7000u;
    reading_t e=r;
    e.pressure_pa=101326u;
    still(&z,t,2);
    assert(height_sample(&z,e,t,++id));
    assert(!height_fix_begin(&z,FIX_LOCAL,90001,t));
    assert(height_fix_begin(&z,FIX_LOCAL,1284,t));
    assert(!height_fix_begin(&z,FIX_ZERO,0,t));
    assert(height_sample(&z,e,t+30u,++id)&&!z.fix.count);
    uint32_t p[]={101322,101325,101329,101326,101327};
    for(unsigned i=0;i<5;i++){
        t+=3000;still(&z,t,2);e.pressure_pa=p[i];
        assert(height_sample(&z,e,t,++id));
        assert(z.fix.count==i+1);
        if(i<4)assert(!z.reference_type && z.fix.kind==FIX_LOCAL);
    }
    assert(z.fix.status==FIX_SUCCESS && !z.fix.kind && z.fix.spread==7);
    assert(fabsf(z.pressure-101326.f)<.03f && abs(z.height10-1284)<=1);
    assert(!height_fix_tick(&z,t+11999u) && height_fix_tick(&z,t+12000u));
    t+=12000u;
    float previous=z.reference,start=z.zero_pa;
    assert(height_fix_begin(&z,FIX_LOCAL,90000,t));
    for(unsigned i=0;i<5;i++){
        t+=3000;still(&z,t,2);e.pressure_pa=p[i];
        assert(height_sample(&z,e,t,++id));
    }
    assert(z.fix.status==FIX_REJECTED && previous==z.reference && start==z.zero_pa);
    assert(height_fix_begin(&z,FIX_ZERO,0,t));
    for(unsigned i=0;i<3;i++){
        t+=3000;still(&z,t,2);e.pressure_pa=i==2?101336:101326;
        assert(height_sample(&z,e,t,++id));
    }
    assert(z.fix.count==1 && z.fix.status==FIX_UNSTEADY);
    int16_t moving[6]={0,0,4096,0,120,0};
    height_axes(&z,moving,t+20);
    assert(!z.fix.count);
    assert(height_sample(&z,e,t+2600,++id)&&!z.fix.count);
    height_fix_cancel(&z,t+2700u);
    assert(!z.fix.kind && z.fix.status==FIX_CANCELLED && previous==z.reference && start==z.zero_pa);
    t+=6000;
    assert(height_fix_begin(&z,FIX_LOCAL,120,t));
    assert(!height_fix_tick(&z,t+44999u)&&height_fix_tick(&z,t+45000u));
    assert(z.fix.status==FIX_TIMEOUT && z.reference==previous);
    t+=45000;
    height_axes(&z,NULL,t);
    assert(height_fix_begin(&z,FIX_ZERO,0,t));
    e.pressure_pa=101282;
    for(unsigned i=0;i<7;i++){
        t+=3000;
        assert(height_sample(&z,e,t,++id));
        if(i<6)assert(z.fix.kind && start==z.zero_pa);
    }
    assert(z.fix.status==FIX_SUCCESS && z.fix.goal==7 && z.delta10==0 && z.zero_pa==101282.f);
    assert(height_fix_begin(&z,FIX_LOCAL,2000,t));
    for(unsigned i=0;i<50;i++){
        t+=20;assert(height_sample(&z,e,t,++id));
    }
    assert(z.fix.count==1 && z.fix.kind && z.reference==previous);
    /* After a gap, require a new group of consecutive observations. */
    t+=6000;assert(height_sample(&z,e,t,++id)&&z.fix.count==1);
    puts("PASS still calibration, trimmed 5 / 7 observations, gesture, spread, impossible reference, timeout, fast repeats, wrap");
}
/* Exercise different wet layer means against an independent double
 * precision atmosphere. This is a synthetic model check, not an accuracy
 * claim about the absolute pressure sensor. */
static double tv(const reading_t *e)
{
    double t=e->temp_centi/100.;
    double vapor=e->rh_centi*.0001*611.2*exp(17.62*t/(243.12+t));
    return (273.15+t)/(1-.378*vapor/e->pressure_pa);
}
static void local_layer(void)
{
    unsigned n=0;
    double peak=0,isa=0;
    for(int temp=-15;temp<=40;temp+=5)for(unsigned rh=15;rh<=90;rh+=25){
        elevation_t z;
        height_reset(&z);
        reading_t a=r,b=r;
        a.temp_centi=temp*100;a.rh_centi=rh*100;
        a.pressure_pa=95350;
        assert(height_sample(&z,a,1000,1));
        assert(height_reference(&z,HEIGHT_LOCAL,4750,1000));
        assert(z.height10==4750 && height_estimate(&z,a)==4750);
        for(int delta=-240;delta<=240;delta+=40){
            b.temp_centi=a.temp_centi-delta*2;
            b.pressure_pa=a.pressure_pa-delta*12;
            b.rh_centi=9800u-a.rh_centi;
            double want=475+.5*(tv(&a)+tv(&b))*287.05/9.80665*log((double)a.pressure_pa/b.pressure_pa);
            double measured=height_estimate(&z,b)*.1;
            double d=fabs(want-measured);
            if(d>peak)peak=d;
            double fixed=fabs(height_absolute(b.pressure_pa,z.reference)*.1-want);
            if(fixed>isa)isa=fixed;
            assert(d<.055);
            n++;
        }
        assert(height_sample(&z,b,17000,2) && height_estimate(&z,b)==z.height10);
        assert(abs(z.delta10+4750-z.height10)<=1);
        assert(height_reference(&z,HEIGHT_QNH,101388,17000));
        assert(!z.local_pa && height_estimate(&z,b)==height_absolute(b.pressure_pa,101388));
        b.valid=false;assert(height_estimate(&z,b)==INT32_MIN);
    }
    assert(peak<.055 && isa>1.0);
    printf("PASS %u synthetic moist layers, numerical max deviation %.3f m vs double model, QNH unchanged\n",n,peak);
}
static void movement(void)
{
    uint32_t t=UINT32_MAX-7000;
    elevation_t z;
    for(unsigned i=0;i<6;i++){
        height_reset(&z);still(&z,t,i);assert(z.imu_mode==IMU_STILL && !z.offset_still);
    }
    /* Picking up and laying the board on a different face must restart
     * a fix even when both endpoints have a 1 g norm. */
    assert(height_fix_begin(&z,FIX_ZERO,0,t));z.fix.count=2;
    t+=3000;still(&z,t,0);
    assert(z.imu_mode==IMU_MOVING && z.fix.count==0 && z.fix.status==FIX_UNSTEADY);
    height_fix_cancel(&z,t);
    height_reset(&z);
    int16_t offset[]={0,0,4380,97,-4,0};
    for(int i=0;i<100;i++){t+=42;height_axes(&z,offset,t);}
    assert(z.imu_mode==IMU_STILL && z.offset_still);
    assert(height_fix_begin(&z,FIX_ZERO,0,t) && z.fix.goal==7);
    for(unsigned i=1;i<=7;i++){
        for(int k=0;k<71;k++)height_axes(&z,offset,t+3000-(70-k)*42);
        t+=3000;
        assert(height_sample(&z,r,t,i));
        if(i<7)assert(z.fix.status==FIX_SAMPLING);
    }
    assert(!z.fix.kind && z.fix.status==FIX_SUCCESS && height_spread(&z)==0u);
    height_reset(&z);
    still(&z,t,0);
    assert(height_fix_begin(&z,FIX_LOCAL,123,t));
    reading_t e=r;
    for(unsigned i=1;i<=5;i++){
        t+=3000;still(&z,t,0);e.pressure_pa+=1;
        assert(height_sample(&z,e,t,i));
    }
    assert(z.fix.status==FIX_UNSTEADY && z.fix.count==1 && !z.reference_type);
    int16_t quiet[]={4096,0,0,3,0,-4};
    height_axes(&z,quiet,t+500u);
    assert(!z.fix.count);
    for(int i=0;i<280;i++){
        double a=i*.0018;
        int16_t slow[]={(int16_t)(4096.*cos(a)),0,(int16_t)(4096.*sin(a)),0,38,0};
        height_axes(&z,slow,t+542u+42u*i);
        if(i>30)assert(z.imu_mode==IMU_MOVING && !z.force_motion);
    }
    assert(height_spread(&z)==UINT32_MAX);
    t+=542u+42u*279u;
    int16_t spin[]={4096,0,0,330,0,0};
    for(unsigned i=0;i<200;i++){t+=42u;height_axes(&z,spin,t);}
    assert(z.imu_mode==IMU_MOVING && !z.offset_still);
    puts("PASS fixed bias 7-point fallback, gaps, 6 poses, gradual tilt, rotation, monotone drift rejects a fix");
}
int main(void)
{
    movement();
    local_layer();
    fix_check();
    assert(height_absolute(101325,101325)==0);
    assert(abs(height_absolute(89875,101325)-10000)<=2);
    assert(height_absolute(105000,101325)<0);
    assert(height_absolute(0,101325)==INT32_MIN);
    elevation_t z;
    height_reset(&z);
    assert(!height_reference(&z,HEIGHT_LOCAL,910,0)&&!height_zero(&z,r,0));
    assert(!height_reference(&z,HEIGHT_QNH,5000,0));
    uint32_t t=UINT32_MAX-3000u;
    for(unsigned i=0;i<6;i++)still(&z,t,i);
    assert(z.imu_mode==IMU_STILL);
    assert(height_sample(&z,r,t,1)&&z.height10==0&&z.delta10==0);
    assert(!height_sample(&z,r,t,1));
    assert(height_reference(&z,HEIGHT_LOCAL,575,t));
    assert(abs(z.height10-575)<=1 && height_calibrated(&z,t+6000));
    assert(height_reference(&z,HEIGHT_QNH,101325,t)&&z.height10==0);
    assert(!height_calibrated(&z,t+8500));
    int64_t raw=0,fused=0;uint32_t seed=44;
    for(unsigned i=2;i<=481;i++){
        t+=3000u;
        still(&z,t,2);
        seed=1664525u*seed+1013904223u;
        int noise=(int)(seed%7u)-3;
        r.pressure_pa=101325+noise;
        assert(height_sample(&z,r,t,i)&&!z.suspect);
        int dm=height_absolute((float)r.pressure_pa,101325);
        raw+=dm*dm;fused+=z.height10*z.height10;
    }
    double a=sqrt(raw/480.)*.1,b=sqrt(fused/480.)*.1;
    assert(b<a*.55);
    printf("PASS simulated still jitter RMS %.3f m -> %.3f m, six orientations, 32-bit rollover\n",a,b);
    t+=3000u;r.pressure_pa=101212u;
    int32_t prev=z.height10;
    assert(height_sample(&z,r,t,482)&&z.suspect&&z.height10==prev);
    t+=3000u;r.pressure_pa=101325u;
    assert(height_sample(&z,r,t,483)&&!z.suspect&&abs(z.height10)<=2);
    assert(height_zero(&z,r,t)&&z.delta10==0);
    int16_t g[6]={4096,0,0,320,200,-220};
    t+=3000u;height_axes(&z,g,t);assert(z.imu_mode==IMU_MOVING);
    r.pressure_pa=101289;
    assert(height_sample(&z,r,t,484)&&z.delta10>20&&z.delta10<32);
    t+=3000u;still(&z,t,5);
    assert(height_sample(&z,r,t,485)&&z.delta10>=28&&z.delta10<=33);
    printf("PASS simulated climb 36 Pa, height change %.1f m in 2 samples, single 113 Pa spike rejected\n",z.delta10*.1);
    t+=3000u;height_axes(&z,NULL,t);
    assert(z.imu_mode==IMU_LOST);
    r.pressure_pa=101325u;
    assert(height_sample(&z,r,t,486)&&z.suspect);
    t+=3000u;
    assert(height_sample(&z,r,t,487)&&!z.suspect&&abs(z.delta10)<7);
    g[0]=INT16_MIN;g[1]=INT16_MAX;g[2]=INT16_MIN;g[3]=g[4]=g[5]=INT16_MIN;
    height_axes(&z,g,t);assert(z.imu_mode==IMU_LOST);
    assert(!height_calibrated(&z,t+10900000u));
    assert(height_sample(&z,r,t+10900000u,488)&&z.reference_old);
    assert(!height_calibrated(&z,t+10900000u));
    assert(height_reference(&z,HEIGHT_STANDARD,0,t)&&!height_calibrated(&z,t));
    r.pressure_pa=29999;assert(!height_sample(&z,r,t,489));
    puts("PASS known height, QNH, expiry, reset, IMU fault and barometric fallback");
}
