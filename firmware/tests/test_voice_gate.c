#include <assert.h>
#include <stdio.h>
#include "voice_gate.h"
static unsigned sample;
static int step(voice_gate_t*g,int amp,unsigned wait){
    int16_t buf[320],boost[320];
    for(int j=0;j<320;j++){sample++;buf[j]=900+((sample/10)%2?amp:-amp);}
    unsigned rms=voice_level(g,buf,boost);
    return voice_endpoint(g,rms,wait);
}
static void waiting(voice_gate_t*g,int n,int level){
    for(int i=0;i<n;i++)assert(step(g,level,400)==GATE_WAIT);
}
int main(void){
    voice_gate_t g={0};
    waiting(&g,399,3);
    assert(step(&g,3,400)==GATE_TIMEOUT&&!g.started);
    g=(voice_gate_t){0};
    waiting(&g,40,4);waiting(&g,1,10000);waiting(&g,250,4);
    assert(!g.started);
    g=(voice_gate_t){0};
    waiting(&g,30,4);waiting(&g,15,24);assert(g.started);
    waiting(&g,28,4);waiting(&g,14,120);waiting(&g,44,4);
    assert(step(&g,4,400)==GATE_SEND);
    g=(voice_gate_t){0};
    waiting(&g,75,4);waiting(&g,60,2000);
    waiting(&g,44,4);int result=step(&g,4,400);
    if(result==GATE_WAIT)result=step(&g,4,400);
    assert(result==GATE_SEND);
    puts("PASS endpoint: DC, low noise, single click, weak speech, 560ms internal pause, 900ms end and 8s follow-up timeout");
}
