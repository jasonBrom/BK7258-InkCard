#include "speech_filter.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    static int16_t data[16000];
    signal_stats_t stats;
    assert(!speech_filter(NULL,0,&stats));
    assert(!speech_filter(data,15999,&stats));
    assert(!speech_filter(data,16000,&stats));
    for(unsigned i=0;i<16000;i++)data[i]=234;
    assert(!speech_filter(data,16000,&stats) && !stats.peak);
    data[8123]=32767;
    assert(!speech_filter(data,16000,&stats) && stats.clipped==1);
    for(unsigned i=0;i<16000;i++)
        data[i]=800+(int)(i%13)-6+(i>=4800 && i<10240?(i%32<16?110:-110):0);
    assert(speech_filter(data,16000,&stats));
    assert(stats.gain==64 && stats.active>=16 && stats.active<=19);
    for(unsigned i=0;i<16000;i++) {
        assert(data[i]>=-24000 && data[i]<=24000);
        data[i]=i%2?32767:-32768;
    }
    assert(speech_filter(data,16000,&stats) && stats.clipped==16000 && stats.gain==1);
    assert(!speech_filter(data,16000,NULL));
    assert(!speech_filter(data,320320,&stats));
    /* A 37.5 ms start-up plateau followed by DC must not open capture. */
    for(unsigned i=0;i<16000;i++)data[i]=i<600?32614:200;
    assert(!speech_filter(data,16000,&stats));
    assert(stats.startup==2560 && !stats.peak);
    /* A single clipped sample after speech onset may not determine gain. */
    for(unsigned i=0;i<16000;i++)
        data[i]=i<600?32614:200+(int)(i%13)-6+(i>=6000 && i<12000?(i%32<16?110:-110):0);
    data[9500]=32767;
    assert(speech_filter(data,16000,&stats));
    assert(stats.gain==64 && stats.clipped==1 && stats.limited>0);
    for(unsigned i=0;i<16000;i++)assert(data[i]>=-24000 && data[i]<=24000);
    for(unsigned i=0;i<2560;i++)assert(data[i]==0);
    /* Small but sustained contrast, and the same floor without speech. */
    for(unsigned i=0;i<16000;i++)data[i]=i%2?20:-20;
    assert(!speech_filter(data,16000,&stats));
    for(unsigned i=0;i<16000;i++){
        int v=i>=4800 && i<11200?37:20;
        data[i]=i%2?v:-v;
    }
    assert(speech_filter(data,16000,&stats) && stats.modest>=19 && stats.active<8);
    static int16_t full[320000];
    for(unsigned i=0;i<320000;i++)full[i]=i%2?32767:-32768;
    assert(speech_filter(full,320000,&stats) && stats.clipped==320000);
    puts("PASS startup, pause gain, isolated saturation, low-level speech, 20 second boundary");
    puts("PASS speech high-pass, silence, DC, click rejection, sustained activity and gain limits");
}
