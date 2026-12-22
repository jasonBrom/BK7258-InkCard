/* Forward-only pressure and six-axis sequences with known, synthetic height.
 * No absolute sensor claim: model BME690 short-term noise with a triangular
 * integer distribution (-3..+3 Pa). Both a source and a combined estimate
 * see identical pressure samples. Weather drift is injected independently. */
#include "elevation.h"
#include <math.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
enum { REST, STEP, STAIRS, LIFT, SLOW, SPIKES, WEATHER, PATHS };
enum { LEVEL, OFFSET, TILTING, MISSING, AXES };
static const char *const titles[]={"flat","step","stairs","lift","slow","spikes","weather"};
static const char *const modes[]={"nominal","offset","tilts","missing"};
static uint32_t random_word(uint32_t *x)
{
    *x=*x*1664525u+1013904223u;return *x;
}
static int noise(uint32_t *seed,int size)
{
    return (int)((random_word(seed)>>14)%(2u*size+1u))-size;
}
static void drive(elevation_t *z,unsigned axis,unsigned k,uint32_t now,uint32_t *seed,bool touched)
{
    if(axis==MISSING){height_axes(z,NULL,now);return;}
    for(int i=0;i<71;i++){
        /* During tilt the norm stays at 1 g and the rate below 4.5 dps.
         * Offset emulates a fixed 68 mg / 6 dps board error. */
        int16_t a[6]={0,0,4096,2,0,-5};
        if(axis==OFFSET){a[2]+=278;a[4]+=96;}
        if(axis==TILTING){
            float angle=(float)(k*71+i)*.00165f;
            a[0]=(int16_t)(4096.f*sinf(angle));a[2]=(int16_t)(4096.f*cosf(angle));
            a[4]=36;
        }
        if(touched && i>=19 && i<27){a[1]+=660;a[5]+=159;}
        for(int j=0;j<6;j++)a[j]+=(int16_t)noise(seed,j<3?8:2);
        height_axes(z,a,now-42u*(70-i));
    }
}
static int position(unsigned path,unsigned i)
{
    int j=(int)i-20;
    if(j<0)return 0;
    switch(path){
    case STEP:return j<36?30:0;
    case STAIRS:return j<10?6*(j+1):j<40?60:j<50?6*(49-j):0;
    case LIFT:return j<6?30*(j+1):j<40?180:j<46?30*(45-j):0;
    case SLOW:return j<30?j+1:j<40?30:j<70?69-j:0;
    default:return 0;
    }
}
int main(void)
{
    for(unsigned mode=0;mode<AXES;mode++)for(unsigned path=0;path<PATHS;path++){
        uint64_t fused=0,raw=0;
        unsigned n=0,changed=0,guard=0,motion=0,quiet=0,peak=0;
        double first=0,confirm=0,late=0;
        for(unsigned run=0;run<48;run++){
            uint32_t noise_seed=0x71236aed+run*39u,imu_seed=0x7ab24u+run*9u;
            elevation_t z; height_reset(&z);
            int before=0;
            for(unsigned i=0;i<100;i++){
                int dm=position(path,i),prev=i?position(path,i-1):0;
                uint32_t when=UINT32_MAX-66000u+3000u*i;
                bool moved=(path==STEP || path==STAIRS) && dm!=prev;
                drive(&z,mode,i,when,&imu_seed,moved);
                double pa=101325.*pow(1.-dm*.1/44330.77,1./.1902632);
                int scatter=(int)((random_word(&noise_seed)>>16)&3u)+(int)((random_word(&noise_seed)>>16)&3u)-3;
                if(path==SPIKES && (i==28 || i==74))scatter+=i==28?-160:60;
                if(path==WEATHER && i>=20)scatter-=(int)((i-20)*3u/8u);
                reading_t r={true,GAS_VALID,2000,5100,(uint32_t)((int)lround(pa)+scatter),85000};
                assert(height_sample(&z,r,when,i+1));
                int direct=height_absolute(r.pressure_pa,101325.f);
                if(i>=16){
                    unsigned err=(unsigned)abs(z.height10-dm);
                    if(err>peak)peak=err;
                    if(i==20)first+=err;
                    if(i==21)confirm+=err;
                    if(i==25)late+=err;
                    fused+=(uint64_t)err*err;
                    raw+=(uint64_t)((direct-dm)*(direct-dm));
                    guard+=z.suspect;changed+=before!=z.height10;
                    motion+=z.imu_mode==IMU_MOVING;quiet+=z.imu_mode==IMU_STILL;
                    n++;
                }
                before=z.height10;
            }
        }
        printf("%s %s %u %u %u %u %u %.4f %.4f %.1f %.3f %.3f %.3f\n",modes[mode],titles[path],n,
            changed,guard,motion,quiet,sqrt((double)raw/n)*.1,sqrt((double)fused/n)*.1,peak*.1,
            first/480.,confirm/480.,late/480.);
    }
    return 0;
}
