#include "spectrum.h"
#include <assert.h>
#include <stdio.h>
static int word(const uint8_t *p){ return (int16_t)((p[0]<<8)|p[1]); }
int main(void)
{
    spectrum_t v;
    spectrum_init(&v);
    uint8_t report[FFT_PACKET]={0};
    for(int n=0;n<1536;n++)assert(spectrum_push(&v,57,report)==(n==1535));
    assert(word(report)==-12000 && word(report+4)==0 && word(report+8)==57);
    for(int i=16;i<144;i++)assert(report[i]==120);
    int tones[]={125,440,1000,2345,4000,7560};
    for(unsigned t=0;t<sizeof(tones)/sizeof(tones[0]);t++){
        for(int n=0;n<1536;n++){
            int x=(int)round(1100+16384*sin(6.283185307179586*n*tones[t]/16000.));
            assert(spectrum_push(&v,x,report)==(n==1535));
        }
        int bin=word(report+4);
        assert(bin>0 && bin<=256 && fabs(bin*31.25-tones[t])<=15.625);
        assert(word(report)>-920 && word(report)<-880);
        assert(report[16+(bin-1)/2]>=5 && report[16+(bin-1)/2]<=8);
        assert(word(report+6)==0);
    }
    for(int n=0;n<1536;n++)spectrum_push(&v,n%2?-32768:32767,report);
    assert(word(report+6)==1536 && word(report+4)>=255 && report[143]==0);
    puts("PASS MIC1 spectrum: DC, silence, 125/440/1000/2345/4000/7560 Hz, RMS dBFS, full-scale clipping");
}
