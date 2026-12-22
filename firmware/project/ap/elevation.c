/* Relative height uses local hypsometry. Barometric altitude uses the
 * standard tropospheric lapse rate. The IMU selects a pressure gain, it
 * never supplies an unbounded position integral or absolute reference. */
#include "elevation.h"
#include <math.h>
#include <limits.h>

static int32_t tenth(float x)
{
    return (int32_t)(x*10.f+(x<0?-.5f:.5f));
}
int32_t height_absolute(float pa,float p0)
{
    if(!(pa>=30000.f && pa<=110000.f && p0>=80000.f && p0<=110000.f))return INT32_MIN;
    return tenth(44330.77f*(1.f-powf(pa/p0,.1902632f)));
}
static float virtual_scale(reading_t e,float pressure)
{
    if(!e.valid || e.temp_centi< -4000 || e.temp_centi>8500 || e.rh_centi>10000)
        return 0.f;
    float t=e.temp_centi*.01f;
    float vapor=611.2f*expf(17.62f*t/(243.12f+t))*(e.rh_centi*.0001f);
    if(vapor>pressure*.15f)return 0.f;
    float tv=(273.15f+t)/(1.f-.378f*vapor/pressure);
    return tv*(287.05f/9.80665f);
}
void height_reset(elevation_t *s)
{
    *s=(elevation_t){.reference=101325.f};
}
bool height_fresh(const elevation_t *s,uint32_t now)
{
    return s->sampled && (uint32_t)(now-s->observed)<=8000u;
}
bool height_calibrated(const elevation_t *s,uint32_t now)
{
    return height_fresh(s,now) && !s->suspect && s->reference_type!=HEIGHT_STANDARD &&
        !s->reference_old && (uint32_t)(now-s->reference_at)<10800000u;
}
bool height_fix_begin(elevation_t *s,unsigned kind,int32_t target10,uint32_t now)
{
    if(s->fix.kind || (kind!=FIX_ZERO && kind!=FIX_LOCAL) ||
       (kind==FIX_LOCAL && (target10< -5000 || target10>90000)))return false;
    s->fix=(height_fix_t){.started=now,.target10=target10,.kind=kind,.status=FIX_SAMPLING,
                         .goal=(s->imu_mode==IMU_LOST || s->offset_still)?FIX_BARO:FIX_STILL};
    s->chart=false;
    s->baro_due=s->imu_due=now;
    return true;
}
static void fix_end(elevation_t *s,unsigned state,uint32_t now)
{
    s->fix.kind=FIX_NONE;s->fix.status=state;s->fix.finished=now;
}
bool height_fix_tick(elevation_t *s,uint32_t now)
{
    if(s->fix.kind && (uint32_t)(now-s->fix.started)>=45000u){
        fix_end(s,FIX_TIMEOUT,now);return true;
    }
    if(!s->fix.kind && s->fix.status!=FIX_READY && (uint32_t)(now-s->fix.finished)>=12000u){
        s->fix.status=FIX_READY;return true;
    }
    return false;
}
void height_fix_cancel(elevation_t *s,uint32_t now)
{
    if(s->fix.kind)fix_end(s,FIX_CANCELLED,now);
}
static void fix_restart(elevation_t *s)
{
    if(!s->fix.kind)return;
    s->fix.count=s->fix.spread=0;
    s->fix.status=FIX_UNSTEADY;
}
void height_axes(elevation_t *s,const int16_t *a,uint32_t now)
{
    /* QMI8658B, 8 g / 2048 dps, 4096 LSB/g and 16 LSB/dps.
     * Use vector change, not just acceleration magnitude. Slow tilts
     * at 1 g and low angular rates must interrupt a calibration too. */
    int64_t acc=0,spin=0,da=0,dg=0;
    bool plausible=a!=NULL;
    bool gap=!s->has_imu || (uint32_t)(now-s->imu_at)>350u;
    if(a)for(int i=0;i<3;i++){
        int32_t x=a[i],w=a[i+3];
        int32_t dx=x-s->still_anchor[i],dw=w-s->still_anchor[i+3];
        acc+=x*x;spin+=w*w;
        da+=(int64_t)dx*dx;dg+=(int64_t)dw*dw;
        if(w< -176 || w>176)plausible=false;
    }
    if(!a || acc<512*512 || acc>INT64_C(12000)*12000){
        if(s->has_imu)fix_restart(s);
        s->force_motion=false;
        s->quiet_frames=s->still_count=0;s->has_imu=s->offset_still=false;
        s->imu_mode=IMU_LOST;return;
    }
    bool shifted=!gap && (da>80*80 || dg>24*24);
    if(gap && s->has_imu)fix_restart(s);
    if(gap || shifted){
        for(int i=0;i<6;i++)s->still_anchor[i]=a[i];
        s->still_since=now;s->still_count=s->quiet_frames=0;
    }
    if(s->still_count<120)++s->still_count;
    s->imu_at=now;s->has_imu=true;
    bool nominal=acc>=3920*3920 && acc<=4272*4272 && spin<=72*72;
    /* Board offsets can exceed our normal motion threshold. Accept
     * only a steady vector for >=4 s, inside broad physical bounds.
     * No DC gyro correction or position integration. The pressure
     * spread and reference checks are still mandatory. */
    bool relaxed=plausible && acc>=3277*3277 && acc<=4915*4915 &&
        s->still_count>=96u && (uint32_t)(now-s->still_since)>=4000u;
    bool moving=shifted || (!nominal && !relaxed);
    /* Changes in orientation without a substantial acceleration or
     * angular impulse inhibit a fix, but do not justify a pressure spike. */
    if((shifted && (da>170*170 || dg>72*72)) || (!nominal && gap)){
        s->force_motion=true;s->force_at=now;
    }
    if(s->force_motion && (uint32_t)(now-s->force_at)>3250u)s->force_motion=false;
    if(moving){
        if(shifted || gap || !plausible || acc<3277*3277 || acc>4915*4915){
            s->had_motion=true;s->moved_at=now;
        }
        s->quiet_frames=0;fix_restart(s);
    }else if(s->quiet_frames<40)++s->quiet_frames;
    if(s->had_motion && (uint32_t)(now-s->moved_at)>3250u)s->had_motion=false;
    s->offset_still=!nominal && relaxed && !s->had_motion;
    bool steady=s->offset_still ||
        (s->quiet_frames>=18 && (uint32_t)(now-s->still_since)>=675u);
    s->imu_mode=s->had_motion?IMU_MOVING:steady?IMU_STILL:IMU_SEARCH;
}
/* The hypsometric relation uses layer-mean virtual temperature. The
 * two measured endpoints provide a local approximation. Avoid applying
 * station temperature to the entire column of air down to sea level.
 * QNH and the uncalibrated scale keep the standard pressure convention. */
static float mean_scale(float a,float b)
{
    if(a>0 && b>0)return .5f*(a+b);
    return a>0?a:b>0?b:8434.5f;
}
static int32_t at_pressure(const elevation_t *s,float pa,float scale)
{
    if(!(pa>=30000.f && pa<=110000.f))return INT32_MIN;
    if(s->reference_type==HEIGHT_LOCAL && s->local_pa>=30000.f && s->local_pa<=110000.f){
        float d=logf(s->local_pa/pa)*mean_scale(s->local_scale,scale);
        return s->local_height10+tenth(d);
    }
    return height_absolute(pa,s->reference);
}
int32_t height_estimate(const elevation_t *s,reading_t endpoint)
{
    float p=(float)endpoint.pressure_pa;
    if(!endpoint.valid || p<30000.f || p>110000.f)return INT32_MIN;
    return at_pressure(s,p,virtual_scale(endpoint,p));
}
static void recompute(elevation_t *s)
{
    s->height10=at_pressure(s,s->pressure,s->latest_scale);
    s->delta10=tenth(logf(s->zero_pa/s->pressure)*mean_scale(s->scale_m,s->latest_scale));
}
bool height_zero(elevation_t *s,reading_t e,uint32_t now)
{
    if(!height_fresh(s,now) || s->suspect)return false;
    s->zero_pa=s->pressure;s->scale_m=virtual_scale(e,s->pressure);
    s->count=s->cursor=0;
    recompute(s);return true;
}
bool height_reference(elevation_t *s,unsigned type,int32_t value,uint32_t now)
{
    if(type>HEIGHT_QNH)return false;
    float p0=101325.f;
    if(type==HEIGHT_LOCAL){
        if(!height_fresh(s,now) || s->suspect || value< -5000 || value>90000)return false;
        p0=s->pressure/powf(1.f-value*.1f/44330.77f,5.25588f);
    }else if(type==HEIGHT_QNH)p0=(float)value;
    if(!(p0>=80000.f && p0<=110000.f))return false;
    s->reference=p0;s->reference_type=type;
    if(type==HEIGHT_LOCAL){
        s->local_pa=s->pressure;
        s->local_height10=value;
        s->local_scale=s->latest_scale;
    }else s->local_pa=0.f;
    s->reference_at=now;s->reference_old=false;
    if(s->sampled)recompute(s);
    return true;
}
/* A local altitude reference and a relative zero both use a new set
 * of still samples. Do not use the pressure captured while the button
 * was pressed. Drop high and low, then average the rest. The spread is
 * a repeatability check only. The sensor's absolute offset is unknown. */
static void fix_observe(elevation_t *s,reading_t e,uint32_t when)
{
    height_fix_t *f=&s->fix;
    if(!f->kind || (int32_t)(when-f->started)<750)return;
    if(height_fix_tick(s,when))return;
    bool baro=s->imu_mode==IMU_LOST || s->offset_still;
    uint32_t gap=when-f->last;
    bool near=(uint32_t)(when-s->imu_at)<=1600u || (uint32_t)(s->imu_at-when)<=1600u;
    if(s->imu_mode!=IMU_LOST && (!s->has_imu || s->imu_mode!=IMU_STILL || !near)){
        fix_restart(s);return;
    }
    unsigned wanted=baro?FIX_BARO:FIX_STILL;
    if(f->goal!=wanted || (f->count && gap>5000u))fix_restart(s);
    f->goal=wanted;
    if(f->count && gap<2400u)return;
    f->last=when;
    f->raw[f->count++]=e.pressure_pa;
    uint32_t hi=0,lo=UINT32_MAX,sum=0;
    for(unsigned i=0;i<f->count;i++){
        uint32_t p=f->raw[i];
        if(p<lo)lo=p;
        if(p>hi)hi=p;
        sum+=p;
    }
    f->spread=hi-lo;
    if(f->spread>8u){
        /* Start a new window at this sample. A subsequent stable floor
         * can still be calibrated within the original 45 s deadline. */
        f->count=1;f->raw[0]=e.pressure_pa;f->status=FIX_UNSTEADY;return;
    }
    f->status=FIX_SAMPLING;
    if(f->count!=wanted)return;
    /* A slow, steady rise can fit within the spread limit. Require a
     * new interval for a monotone excursion of four or more pascals. */
    if(f->spread>=4u){
        bool rises=false,falls=false;
        for(unsigned j=1;j<wanted;j++){
            rises|=f->raw[j]>f->raw[j-1];falls|=f->raw[j]<f->raw[j-1];
        }
        if(!rises || !falls){
            f->count=1;f->raw[0]=e.pressure_pa;f->status=FIX_UNSTEADY;return;
        }
    }
    float old=s->pressure;
    s->pressure=(float)(sum-lo-hi)/(float)(wanted-2u);
    bool zero=f->kind==FIX_ZERO;
    bool ok=zero?height_zero(s,e,when):height_reference(s,HEIGHT_LOCAL,f->target10,when);
    if(!ok)s->pressure=old;
    fix_end(s,ok?FIX_SUCCESS:FIX_REJECTED,when);
}
/* Causal seven-point local line for gentle ascents. Only accept a
 * coherent change over 18 seconds; the endpoints and middle samples
 * must progress in the same direction. No extrapolation to future time. */
static bool height_line(elevation_t *s,uint32_t pa,float *now)
{
    if(s->tracked==7)for(unsigned j=1;j<7;j++)s->track[j-1]=s->track[j];
    else s->tracked++;
    s->track[s->tracked-1]=pa;
    if(s->tracked<7)return false;
    int sum=0,num=0,squares=0;
    for(int i=0;i<7;i++){
        int x=(int)s->track[i]-(int)pa;
        if(x< -32 || x>32)return false;
        sum+=x;num+=(i-3)*x;squares+=x*x;
    }
    const uint32_t *p=s->track;
    int early=3*(int)(p[0]+p[1]),mid=2*(int)(p[2]+p[3]+p[4]),late=3*(int)(p[5]+p[6]);
    if(num<22 && num> -22)return false;
    if(late-early> -22 && late-early<22)return false;
    if(num>0?(mid-early<4 || late-mid<4):(mid-early> -4 || late-mid> -4))return false;
    if(28*squares-4*sum*sum-num*num>28*30)return false;
    *now=(float)pa+(4*sum+3*num)/28.f;
    return fabsf((float)pa-*now)<=4.f;
}
unsigned height_spread(const elevation_t *s)
{
    if(s->tracked!=7u)return UINT32_MAX;
    uint32_t lo=s->track[0],hi=lo;
    for(unsigned i=1;i<7;i++){
        if(s->track[i]<lo)lo=s->track[i];
        if(s->track[i]>hi)hi=s->track[i];
    }
    return hi-lo;
}
bool height_sample(elevation_t *s,reading_t e,uint32_t when,uint32_t serial)
{
    if(!e.valid || e.pressure_pa<30000u || e.pressure_pa>110000u ||
        (s->sampled && s->serial==serial))return false;
    if(!s->reference)s->reference=101325.f;
    if(s->reference_type && (uint32_t)(when-s->reference_at)>=10800000u &&
        (int32_t)(when-s->reference_at)>=0)s->reference_old=true;
    uint32_t age=when-s->observed;
    float p=(float)e.pressure_pa;
    if(!s->sampled || age<2400u || age>4500u)s->tracked=0;
    float fitted=0;
    bool line=height_line(s,e.pressure_pa,&fitted);
    int trend=line?(s->track[0]+s->track[1]<s->track[5]+s->track[6]?1:-1):0;
    line=line && trend==s->line_direction;
    s->line_direction=trend;
    if(!s->sampled || age>12500u){
        s->pressure=p;s->suspect=false;s->accepted=0;s->recent_change=0;
        s->count=s->cursor=0;
    }else{
        /* A 3 s low-power observation has about 1–3 Pa short-term scatter
         * in our bench capture. Large isolated changes need support from
         * motion or the next pressure sample. A lift at constant velocity
         * need not produce detectable acceleration, so do not lock height. */
        bool near=s->has_imu && ((uint32_t)(when-s->imu_at)<1600u ||
                                (uint32_t)(s->imu_at-when)<1600u);
        bool moving=near && s->imu_mode==IMU_MOVING;
        bool still=near && s->imu_mode==IMU_STILL;
        float d=p-s->pressure,prior=s->raw_prior-s->pressure;
        float mag=fabsf(d);
        bool supported=fabsf(prior)>7.f && prior*d>0 &&
            (fabsf(p-s->raw_prior)<12.f || (mag>=fabsf(prior) && mag<3.f*fabsf(prior)));
        float delta=p-s->raw_prior;
        /* The last accepted raw increment, not the residual after smoothing,
         * is evidence of continuing travel. Constant-velocity motion need
         * not produce acceleration. Reject abrupt reversals and isolated
         * jumps until the next barometric observation. */
        bool continuing=age<=4800u && s->recent_change*delta>0.f &&
            fabsf(delta)>=.22f*fabsf(s->recent_change) &&
            fabsf(delta)<=2.25f*fabsf(s->recent_change);
        bool landed=age<=4800u && fabsf(s->recent_change)>=14.f && fabsf(delta)<=4.f;
        bool impulse=moving && s->force_motion;
        s->suspect=mag>(impulse?48.f:14.f) && !supported && !continuing;
        s->recent_change=0.f;
        if(!s->suspect){
            float gain=impulse?.81f:still?.13f:.32f;
            if(mag>14.f && (supported || continuing))gain=.975f;
            else if(mag>6.f && (supported || continuing || impulse))gain=.89f;
            else if(mag>4.f && !impulse && fabsf(prior)>3.f && prior*d>0)gain=.58f;
            if(landed)s->pressure=(p+s->raw_prior)*.5f;
            else if(line && mag<9.f && !impulse)s->pressure+=.72f*(fitted-s->pressure);
            else s->pressure+=gain*d;
            if((impulse || supported || continuing) && fabsf(delta)>=6.f && fabsf(delta)<225.f)
                s->recent_change=delta;
            if(s->pressure<30000.f)s->pressure=30000.f;
            if(s->pressure>110000.f)s->pressure=110000.f;
        }
    }
    s->raw_prior=p;s->serial=serial;
    if(s->suspect){s->tracked=0;fix_restart(s);return true;}
    s->observed=when;s->sampled=true;
    float scale=virtual_scale(e,s->pressure);
    if(scale>0 || age>12500u)s->latest_scale=scale;
    if(!s->zero_pa)s->zero_pa=s->pressure;
    if(!s->scale_m)s->scale_m=scale;
    ++s->accepted;
    fix_observe(s,e,when);
    recompute(s);
    s->history[s->cursor++]=s->delta10;
    s->cursor%=HEIGHT_HISTORY;
    if(s->count<HEIGHT_HISTORY)++s->count;
    return true;
}
