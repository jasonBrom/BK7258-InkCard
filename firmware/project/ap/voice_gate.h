#pragma once
#include "speech_filter.h"
#include <string.h>

/* One frame is 20 ms, captured as mono after extracting ADCL. Estimate
 * noise only outside speech. Do not interpret a switch click as a question. */
typedef struct {
    int32_t dc1, dc2;
    unsigned floor_q8,level,seen,run,active,first,last;
    bool started;
} voice_gate_t;

static inline unsigned voice_level(voice_gate_t *g,const int16_t *src,int16_t *dst)
{
    int16_t hp[VOICE_FRAME_SAMPLES];
    if(!g->seen)g->dc1=(int32_t)src[0]*4096;
    for(unsigned i=0;i<VOICE_FRAME_SAMPLES;i++){
        int32_t x=(int32_t)src[i]*4096;
        g->dc1+=(x-g->dc1)/36;
        int32_t h=x-g->dc1;
        g->dc2+=(h-g->dc2)/36;
        int32_t y=(h-g->dc2)/4096;
        hp[i]=y>32767?32767:y< -32768?-32768:y;
    }
    unsigned level=signal_rms(hp);
    if(!g->seen){
        g->floor_q8=(level>24?24:level)*256;
        g->level=80;
    }
    g->seen++;
    if(dst){
        /* Smoothed gain keeps a weak capsule usable by the fixed vocabulary model. */
        if(level>g->level)g->level=level;
        else g->level=(g->level*31+level)/32;
        unsigned gain=5500/(g->level+1);
        if(gain>56)gain=56;
        if(!gain)gain=1;
        for(unsigned i=0;i<VOICE_FRAME_SAMPLES;i++){
            int32_t v=(int32_t)hp[i]*gain;
            dst[i]=v>28000?28000:v< -28000?-28000:v;
        }
    }
    memset(hp,0,sizeof hp);
    return level;
}

enum { GATE_WAIT, GATE_SEND, GATE_TIMEOUT };
static inline int voice_endpoint(voice_gate_t*g,unsigned rms,unsigned wait_frames)
{
    unsigned floor=g->floor_q8>>8;
    unsigned trigger=floor*2+4,hold=floor+floor/2+3;
    if(trigger<12)trigger=12;
    if(hold<10)hold=10;
    if(rms>=(g->started?hold:trigger)){
        if(!g->run&&!g->started)g->first=g->seen;
        g->run++;g->active++;g->last=g->seen;
        if(g->run>=4)g->started=true;
    }else{
        g->run=0;
        if(!g->started){
            if(rms<floor)g->floor_q8=(g->floor_q8*3+256*rms)/4;
            else if(rms<256)g->floor_q8=(g->floor_q8*31+256*rms)/32;
        }
    }
    if(g->started && g->seen-g->last>=45){
        if(g->active>=8)return GATE_SEND;
        g->started=false;g->run=g->active=0;
    }
    return !g->started&&g->seen>=wait_frames?GATE_TIMEOUT:GATE_WAIT;
}
