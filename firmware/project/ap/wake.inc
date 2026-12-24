/* One worker owns both local recognition and dialogue. The media player
 * acquires busy first and waits until the ADC has been released. */
#include "voice_gate.h"
static bool wake_allowed,wake_owns;
static unsigned wake_hits,wake_other,wake_frames,wake_failures,wake_peak,wake_avg,wake_slow;
static uint32_t wake_retry;
static codec_t *warm_mic;
static bool woke;
static unsigned round_count,elapsed_encode,elapsed_first;
static uint32_t last_sent;
void voice_wake_allow(bool yes)
{
    unsigned f=rtos_enter_critical();
    bool start=yes && !wake_allowed && worker;
    wake_allowed=yes;
    rtos_exit_critical(f);
    if(start)rtos_set_semaphore(&command);
}
static bool wake_can_follow(void)
{
    unsigned f=rtos_enter_critical();
    bool yes=wake_allowed && !(voice_options()&ASSIST_SINGLE);
    rtos_exit_critical(f);
    return yes;
}
static bool wake_can_run(bool claim)
{
    unsigned f=rtos_enter_critical();
    bool ok=wake_allowed && !(voice_options()&ASSIST_PRESS) && !busy && !bridge.address.sin_port;
    if(ok&&claim)wake_owns=true;
    rtos_exit_critical(f);
    return ok;
}
static bool wake_release_wait(void)
{
    for(unsigned i=0;i<160;i++){
        unsigned f=rtos_enter_critical();
        bool free_now=!wake_owns;
        rtos_exit_critical(f);
        if(free_now)return true;
        rtos_delay_milliseconds(5);
    }
    return false;
}
static void drop_mic(codec_t *c)
{
    if(!c)return;
    codec_close(c);
    mbedtls_platform_zeroize(c,sizeof(*c));
    os_free(c);
}
static bool wait_wake(void)
{
    if(!net_online()||(wake_retry&&(int32_t)(rtos_get_time()-wake_retry)<0)||!wake_can_run(true))return false;
    bool model=false,hit=false,failure=false;
    codec_t *c=os_zalloc(sizeof(*c));
    int16_t frame[320] __attribute__((aligned(4)));
    int16_t samples[800] __attribute__((aligned(4)));
    unsigned used=0,settle=MIC_WARMUP_FRAMES;
    voice_gate_t agc={0};
    if(!c){failure=true;goto end;}
    c->dma=DMA_ID_MAX;
    bk_pm_module_vote_cpu_freq(PM_DEV_ID_AUDIO,PM_CPU_FRQ_480M);
    if(!(model=wake_model_open())){failure=true;goto end;}
    if(!codec_open(c,true)){failure=true;goto end;}
    uint32_t progress=rtos_get_time();
    wake_retry=0;
    while(wake_can_run(false)){
        if(ring_buffer_get_fill_size(&c->ring)<2*FRAME){
            if(rtos_get_time()-progress>500){failure=true;break;}
            rtos_delay_milliseconds(5);continue;
        }
        if(!adc_pair_read(c,(uint8_t*)frame)){failure=true;break;}
        progress=rtos_get_time();
        if(settle){settle--;continue;}
        unsigned amp=voice_level(&agc,frame,samples+used);
        if(amp>wake_peak)wake_peak=amp;
        wake_avg=(wake_avg*15+amp)/16;
        used+=320;
        if(used<480)continue;
        uint32_t t=rtos_get_time();
        int rc=wake_model_feed(samples);
        if(rtos_get_time()-t>29)wake_slow++;
        wake_frames++;
        used-=480;
        if(used)memmove(samples,samples+480,used*sizeof(int16_t));
        if(rc<0){failure=true;break;}
        if(rc==2)wake_other++;
        if(rc==1&&net_online()){
            unsigned f=rtos_enter_critical();
            if(wake_allowed && !(voice_options()&ASSIST_PRESS) && !busy&&!bridge.address.sin_port){
                busy=hit=true;route=XIAOZHI;
                __atomic_store_n(&finish,false,__ATOMIC_RELEASE);
                __atomic_store_n(&cancel,false,__ATOMIC_RELEASE);
                publish(VOICE_STARTING);
                wake_hits++;
            }
            rtos_exit_critical(f);
            break;
        }
    }
end:
    if(model)wake_model_close();
    if(failure){
        wake_retry=rtos_get_time()+4000;
        wake_failures++;
        BK_LOGW("ink","wake engine retry model=%u\r\n",model);
    }
    /* A manual press can use the same settled ADC. No wake audio is ever
     * copied to the question buffer. Drain through the end of the chirp. */
    unsigned lock=rtos_enter_critical();
    bool keep=c&&c->started&&!failure&&!settle&&busy&&voice_state()==VOICE_STARTING&&
              !bridge.address.sin_port&&route==XIAOZHI;
    rtos_exit_critical(lock);
    if(keep){
        if(hit && !cancelled() && !(voice_options()&ASSIST_LIGHT))board_beep();
        warm_mic=c;
    }else if(c){
        if(c->capture)drop_mic(c);
        else{os_free(c);bk_pm_module_vote_cpu_freq(PM_DEV_ID_AUDIO,PM_CPU_FRQ_DEFAULT);}
    }
    mbedtls_platform_zeroize(samples,sizeof samples);
    mbedtls_platform_zeroize(frame,sizeof frame);
    lock=rtos_enter_critical();wake_owns=false;rtos_exit_critical(lock);
    return hit;
}
