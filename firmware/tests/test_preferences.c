/* Production option store and local wake gate, with RAM flash and a
 * deterministic PCM source. No calls reach a speaker, mic or network. */
#include "voice.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t slots[2][12];
static int size[2],fail=-1,bad_read=-1;
static unsigned write_ops;
static int slot_for(const char *key){
    if(!strcmp(key,"ink.voice0"))return 0;
    assert(!strcmp(key,"ink.voice1"));return 1;
}
int bk_get_env_enhance(const char *key,void *p,int len){
    int i=slot_for(key);
    assert(len==12);
    if(bad_read==i)return -1;
    memcpy(p,slots[i],(unsigned)len);return size[i];
}
int bk_set_env_enhance(const char *key,const void *p,int len){
    int i=slot_for(key);
    assert(len==12);
    if(fail==i)return 1;
    memcpy(slots[i],p,(unsigned)len);size[i]=len;write_ops++;
    return 0;
}
static bool speaker=true;
bool voice_speaker_enabled(void){return speaker;}
void voice_toggle_speaker(void){speaker=!speaker;}
#include "assistant_store.inc"
enum { XIAOZHI=0,FRAME=640,DMA_ID_MAX=4,PM_DEV_ID_AUDIO=1,PM_CPU_FRQ_480M=2,PM_CPU_FRQ_DEFAULT=0 };
typedef struct {int dma,ring;bool started,capture;} codec_t;
static struct {struct {unsigned sin_port;} address;} bridge;
static bool busy,cancel,finish,leave_at_hit,online=true;
static unsigned route,mic_opened,chirps,closes,counter;
static int current;
static unsigned rtos_enter_critical(void){return 0;}
static void rtos_exit_critical(unsigned lock){assert(!lock);}
static void rtos_delay_milliseconds(int t){counter+=(unsigned)t;}
static unsigned rtos_get_time(void){return ++counter;}
static bool net_online(void){return online;}
static bool cancelled(void){return cancel;}
static void board_beep(void){chirps++;}
static void mbedtls_platform_zeroize(void*p,size_t n){memset(p,0,n);}
static void *os_zalloc(size_t n){return calloc(1,n);}
static void os_free(void*p){free(p);}
static void bk_pm_module_vote_cpu_freq(int mod,int vote){assert(mod==1 && (vote==0||vote==2));}
static bool wake_model_open(void){return true;}
static void wake_model_close(void){}
static int wake_model_feed(const int16_t *p){
    assert(!p[0]);
    if(leave_at_hit)voice_wake_allow(false);
    return 1;
}
static bool codec_open(codec_t *c,bool input){
    assert(input);c->started=c->capture=true;mic_opened++;return true;
}
static void codec_close(codec_t *c){assert(c->started);closes++;}
static int ring_buffer_get_fill_size(int *p){(void)p;return FRAME*2;}
static bool adc_pair_read(codec_t *c,uint8_t *p){assert(c->capture);memset(p,0,FRAME);return true;}
static void publish(int s){current=s;}
int voice_state(void){return current;}
#define BK_LOGW(...) ((void)0)
static unsigned worker=1, command;
static void rtos_set_semaphore(unsigned *p){assert(p==&command);++command;}
#include "wake.inc"
static void check_mode(unsigned n)
{
    voice_wake_allow(false);
    assert(!wake_can_follow()&&!wake_can_run(false)&&!wait_wake());
    assert(voice_options_save(n) && !voice_options_fault());
    assert(speaker==!(n&ASSIST_MUTE));
    unsigned count=write_ops;
    voice_toggle_speaker();assert(voice_options_save(n) && write_ops==count);
    assert(speaker==!(n&ASSIST_MUTE));
    assistant_apply(0,false,false);assistant_boot();
    assert(voice_options()==n && !voice_options_fault() && speaker==!(n&ASSIST_MUTE));
    unsigned microphones=mic_opened,beeps=chirps;
    unsigned events=command;
    voice_wake_allow(true);voice_wake_allow(true);
    assert(command==events+1u);
    assert(wake_can_follow()==!(n&ASSIST_SINGLE));
    online=false;assert(!wait_wake());online=true;
    bridge.address.sin_port=1;assert(!wait_wake());bridge.address.sin_port=0;
    assert(mic_opened==microphones);
    leave_at_hit=true;
    assert(!wait_wake() && !warm_mic && chirps==beeps && !busy);
    assert(wake_release_wait() && closes==mic_opened);
    leave_at_hit=false;voice_wake_allow(true);
    bool enabled=!(n&ASSIST_PRESS);
    assert(wait_wake()==enabled);
    assert(busy==enabled && mic_opened==microphones+2u*(unsigned)enabled);
    assert(chirps==beeps+(enabled && !(n&ASSIST_LIGHT)));
    drop_mic(warm_mic);warm_mic=NULL;busy=false;
    assert(wake_release_wait() && !wake_owns && closes==mic_opened);
    voice_wake_allow(false);
}
int main(void)
{
    (void)last_sent;(void)elapsed_encode;(void)elapsed_first;(void)round_count;(void)woke;
    assistant_boot();assert(!voice_options_fault() && !voice_options() && !write_ops);
    for(unsigned n=0;n<48;n++)check_mode(n);
    assert(!voice_options_save(48) && !voice_options_save(64));
    assert(voice_options_save(0));
    for(unsigned j=0;j<192;j++){
        uint8_t *byte=&slots[j/96][j%96/8];
        *byte^=1u<<(j%8);assistant_boot();
        assert(voice_options_fault() && voice_options()==ASSIST_RESTRICTED && !speaker);
        *byte^=1u<<(j%8);assistant_boot();assert(!voice_options_fault() && !voice_options());
    }
    for(int i=0;i<2;i++){
        size[i]=0;assistant_boot();assert(voice_options_fault() && !speaker);size[i]=12;
        assert(voice_options_save(ASSIST_RESTRICTED));
        fail=i;assert(!voice_options_save(0) && voice_options_fault());
        fail=-1;assistant_boot();assert(voice_options()==ASSIST_RESTRICTED);
        assert(voice_options_save(ASSIST_RESTRICTED));
        bad_read=i;assert(!voice_options_save(0));assert(voice_options()==ASSIST_RESTRICTED);
        bad_read=-1;assert(voice_options_save(ASSIST_RESTRICTED));
    }
    printf("PASS 48 option sets, 192 single-bit faults, torn writes, readback failure, wake, cancel, follow, LED only, %u simulated mic releases\n",closes);
    return 0;
}
