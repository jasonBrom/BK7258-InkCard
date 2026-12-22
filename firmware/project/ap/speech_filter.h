#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* One complete utterance, 16 kHz mono. No outside state or dynamic memory. */
enum { VOICE_FRAME_SAMPLES=320, MIC_WARMUP_FRAMES=35, MIC_WARMUP_MS=20*MIC_WARMUP_FRAMES };
typedef struct {
    unsigned floor, peak, active, gain, clipped, max_rms;
    unsigned high_rms, limited, startup, modest;
} signal_stats_t;

static inline unsigned signal_rms(const int16_t *p)
{
    uint64_t e=0;
    for(unsigned i=0;i<VOICE_FRAME_SAMPLES;i++) e+=(int32_t)p[i]*p[i];
    e/=VOICE_FRAME_SAMPLES;
    unsigned a=0,b=32769;
    while(a+1<b){
        unsigned m=(a+b)/2;
        if(m*m<=e)a=m;else b=m;
    }
    return a;
}

/* Unit bins up to 255 counts, then 32-count bins up to 8191.
 * Saturated bins imply unity gain. Keep the original 255 floor ceiling
 * so that loud speech filling the whole recording is not rejected. */
static inline unsigned speech_bin(unsigned x)
{ return x<256 ? x : x>=8192 ? 504 : 256+(x-256)/32; }
static inline unsigned speech_bin_max(unsigned b)
{ return b<256 ? b : b==504 ? 32768 : 287+(b-256)*32; }

static inline int16_t speech_limit(int32_t s,signal_stats_t *st)
{
    int32_t a=s<0?-s:s;
    if(a>18000){
        int32_t excess=a-18000;
        a=24000-36000000/(6000+excess);
        st->limited++;
    }
    return (int16_t)(s<0?-a:a);
}

static inline bool speech_filter(int16_t *pcm,size_t count,signal_stats_t *st)
{
    if(!st)return false;
    *st=(signal_stats_t){0};
    if(!pcm || count<3200 || count%320 || count>320000)return false;
    const unsigned frames=(unsigned)(count/320);
    uint16_t hist[505]={0}, rms[1000];
    /* A stuck near-rail DC start can persist after powering the bias.
     * Only suppress the prefix if it is demonstrably flat and near rail. */
    unsigned flat=0;
    while(flat<160 && pcm[flat]==pcm[0])flat++;
    if(flat==160 && (pcm[0]>30000 || pcm[0]<-30000))st->startup=2560;
    int32_t dc1=pcm[st->startup]*4096, dc2=0;
    for(unsigned i=0;i<count;i++){
        int32_t x=pcm[i];
        if(x>=32760 || x<=-32760)st->clipped++;
        /* Two DC blockers at about 72 Hz each. Keep precision between poles. */
        if(i<st->startup)pcm[i]=0;
        else {
            dc1+=(4096*x-dc1)/36;
            int32_t hp=x*4096-dc1;
            dc2+=(hp-dc2)/36;
            int32_t y=(hp-dc2)/4096;
            if(y>32767)y=32767;
            if(y< -32767)y=-32767;
            pcm[i]=(int16_t)y;
            unsigned a=(unsigned)(y<0?-y:y);
            if(a>st->peak)st->peak=a;
        }
        if(i%320==319){
            unsigned r=signal_rms(pcm+i-319);
            rms[i/320]=(uint16_t)r;
            if(i>=st->startup)hist[speech_bin(r)]++;
            if(r>st->max_rms)st->max_rms=r;
        }
    }
    unsigned seen=0,n=frames-st->startup/320;
    for(unsigned b=0;b<505;b++){
        seen+=hist[b];
        if(seen*5>=n){st->floor=b>255?255:b;break;}
    }
    /* The 95th percentile of frame RMS ignores an isolated click. */
    seen=0;
    for(unsigned b=0;b<505;b++){
        seen+=hist[b];
        if(seen*100>=n*95){st->high_rms=speech_bin_max(b);break;}
    }
    unsigned threshold=st->floor*2+3;
    if(threshold<12)threshold=12;
    unsigned moderate=st->floor*3/2+2;
    if(moderate<10)moderate=10;
    unsigned run=0,longest=0;
    for(unsigned j=0;j<frames;j++){
        if(rms[j]>=threshold)st->active++;
        if(rms[j]>=moderate){
            st->modest++;
            if(++run>longest)longest=run;
        }else run=0;
    }
    if(!st->peak || (st->active<8 && (st->modest<16 || longest<5)))return false;
    unsigned ref=st->high_rms;
    if(ref<threshold)ref=threshold;
    unsigned gain=6800/ref;
    if(gain>64)gain=64;
    if(st->floor && gain>1300/st->floor)gain=1300/st->floor;
    if(!gain)gain=1;
    st->gain=gain;
    /* Attenuate pauses gently with 60 ms look-ahead and 160 ms hangover.
     * Keep the quietest consonants at a nonzero level. Ramp within frames. */
    unsigned hold=0;
    int32_t prev=256;
    for(unsigned j=0;j<frames;j++){
        if(rms[j]>=moderate)hold=9;
        else if(hold)hold--;
        bool soon=false;
        for(unsigned k=j+1;k<frames && k<=j+3;k++)
            if(rms[k]>=moderate)soon=true;
        int32_t next=hold||soon?256:(prev>104?prev-24:80);
        for(unsigned k=0;k<320;k++){
            int32_t env=prev+((next-prev)*(int32_t)(k+1))/320;
            int32_t v=(pcm[j*320+k]*(int32_t)gain*env)/256;
            unsigned pos=j*320+k;
            if(st->startup && pos>=st->startup && pos<st->startup+640)
                v=(int32_t)((int64_t)v*(pos-st->startup)/640);
            pcm[pos]=speech_limit(v,st);
        }
        prev=next;
    }
    return true;
}
