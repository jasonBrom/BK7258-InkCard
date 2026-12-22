/* Link with libopus. No microphones, loudspeakers, network or user files. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
typedef struct OpusDecoder OpusDecoder;
typedef struct OpusEncoder OpusEncoder;
extern int opus_decoder_get_size(int);
extern int opus_decoder_init(OpusDecoder*,int,int);
extern int opus_decode(OpusDecoder*,const unsigned char*,int,int16_t*,int,int);
extern OpusEncoder *opus_encoder_create(int,int,int,int*);
extern int opus_encode(OpusEncoder*,const int16_t*,int,unsigned char*,int);
extern void opus_encoder_destroy(OpusEncoder*);
enum {FRAME=640,X_AUDIO=1500,SAMPLE_RATE=16000,VOICE_TEXT=12,VOICE_PLAYING=3};
typedef struct {int ring;} codec_t;
typedef struct {bool mqtt;int protocol;unsigned char buf[2048];} xclient_t;
static struct {unsigned played,play_samples,play_fault;} xstat;
static bool cancel,stalled,fail_dac,fail_alloc,short_write;
static unsigned clockms,opened,closed,bytes,peak;
static int state;
static bool cancelled(void){return cancel;}
static int voice_state(void){return state;}
static void publish(int s){state=s;}
static unsigned xbe16(const unsigned char*p){return (p[0]<<8)|p[1];}
static uint32_t xbe32(const unsigned char*p){return ((uint32_t)xbe16(p)<<16)|xbe16(p+2);}
static uint32_t rtos_get_time(void){return clockms;}
static void rtos_delay_milliseconds(unsigned ms){clockms+=ms;}
static void mbedtls_platform_zeroize(void*p,size_t n){memset(p,0,n);}
static void xwipe(void*p,size_t n){if(p){memset(p,0,n);free(p);}}
static void *psram_malloc(size_t n){return fail_alloc?NULL:malloc(n);}
static void *os_zalloc(size_t n){return calloc(1,n);}
#define os_free free
static bool codec_open(codec_t*c,bool capture){
    assert(c&&!capture&&opened==closed);opened++;return !fail_dac;
}
static void codec_close(codec_t*c){assert(c&&opened==closed+1);closed++;}
static unsigned ring_buffer_get_fill_size(int*r){
    if(*r>0&&!stalled)*r-=FRAME;
    return *r>0?(unsigned)*r:0;
}
static unsigned ring_buffer_get_free_size(int*r){
    return stalled?0:9*FRAME+8-ring_buffer_get_fill_size(r);
}
static unsigned ring_buffer_write(int*r,uint8_t*p,unsigned n){
    assert(n<=FRAME&&n%2==0);
    if(short_write)return 0;
    for(unsigned i=0;i<n/2;i++){
        unsigned k=abs(((int16_t*)p)[i]);if(k>peak)peak=k;
    }
    *r+=n;bytes+=n;return n;
}
#include "xz_speaker.inc"
static unsigned frame(xclient_t*c,int rate){
    int err;
    OpusEncoder*enc=opus_encoder_create(rate,1,2048,&err);
    assert(enc&&!err);
    int16_t tone[1440];
    for(unsigned i=0;i<1440;i++)tone[i]=(int16_t)((i%40)*600-12000);
    int h=c->mqtt?0:c->protocol==2?16:c->protocol==3?4:0;
    memset(c->buf,0,sizeof c->buf);
    int n=opus_encode(enc,tone,rate*60/1000,c->buf+h,1276);
    assert(n>0);opus_encoder_destroy(enc);
    if(h==16)c->buf[1]=2;
    if(h){c->buf[h-2]=n>>8;c->buf[h-1]=n;}
    return n+h;
}
int main(void){
    xclient_t c={0};
    xspeaker_t s={0};
    assert(voice_speaker_enabled());
    for(int k=1;k<=4;k++){
        c.protocol=k;c.mqtt=k==4;
        state=k==1?0:VOICE_TEXT;
        unsigned n=frame(&c,k<3?16000:24000);
        for(int i=0;i<3;i++)xspeaker_feed(&s,&c,n);
        assert(state==(k==1?VOICE_PLAYING:VOICE_TEXT));
        assert(xstat.played==(unsigned)k*3&&!xstat.play_fault);
        xspeaker_close(&s,true);
        assert(!s.dec&&!s.dac&&opened==closed&&opened==(unsigned)k);
    }
    assert(bytes==12*1920&&peak>1000&&peak<=21845&&xstat.play_samples==12*960);
    printf("PASS libopus 16/24 kHz -> 16 kHz mono, WS v1/v2/v3 + MQTT/UDP, %u frames, %u PCM bytes, peak %u, mock DAC\n",xstat.played,bytes,peak);
    unsigned n=frame(&c,24000);
    voice_toggle_speaker();
    xspeaker_feed(&s,&c,n);
    assert(!s.dac&&!s.dec&&opened==4);
    voice_toggle_speaker();
    xspeaker_feed(&s,&c,n);
    assert(opened==5);voice_toggle_speaker();
    xspeaker_feed(&s,&c,n);assert(!s.dac&&!s.dec&&closed==5);
    voice_toggle_speaker();
    xspeaker_feed(&s,&c,n);
    cancel=true;unsigned t=clockms;
    xspeaker_close(&s,true);assert(opened==closed&&t==clockms);cancel=false;
    c.mqtt=false;c.protocol=2;n=frame(&c,16000);c.buf[15]^=1;
    xspeaker_feed(&s,&c,n);assert(xstat.play_fault==1&&!s.dac&&!s.dec);
    n=frame(&c,16000);fail_alloc=true;
    xspeaker_feed(&s,&c,n);assert(xstat.play_fault==2&&s.disabled&&!s.dac);
    fail_alloc=false;
    for(int k=0;k<4;k++){
        memset(&s,0,sizeof s);xstat.play_fault=0;
        fail_dac=k==0;short_write=k==1;stalled=k==2;
        t=clockms;xspeaker_feed(&s,&c,n);
        if(k==3)stalled=true;
        xspeaker_close(&s,true);
        assert(opened==closed&&xstat.play_fault==3&&!s.dec&&!s.dac&&clockms-t<=605);
    }
    puts("PASS mute before/during audio, cancellation, bad header, allocation failure, DAC failure, short write, write/drain timeout and cleanup");
}
