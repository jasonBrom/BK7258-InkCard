/* Network preparation and the microphone overlap. Only the connector may
 * touch TLS until it returns the client. No PCM is accessible to it. */
static beken_semaphore_t dial_start,dial_finished;
static beken_thread_t dial_task;
static xclient_t *dial_client;
static int dial_result;
static bool capture_in_progress,closed_early,dial_reuse;
static void dial_loop(void *arg)
{
    (void)arg;
    for(;;){
        if(rtos_get_semaphore(&dial_start,BEKEN_WAIT_FOREVER)!=BK_OK)continue;
        dial_result=dial_reuse?VOICE_READY:xconfig(dial_client);
        while(dial_result==VOICE_READY && xalive() &&
              __atomic_load_n(&capture_in_progress,__ATOMIC_ACQUIRE)){
            if(xpreflight(dial_client,40)<0){
                xfail(39);dial_result=VOICE_ERROR;break;
            }
        }
        if(dial_result!=VOICE_READY)__atomic_store_n(&closed_early,true,__ATOMIC_RELEASE);
        rtos_set_semaphore(&dial_finished);
    }
}
static bool dial_available(void)
{
    if(dial_task)return true;
    if(!dial_start&&rtos_init_semaphore(&dial_start,1)!=BK_OK)return false;
    if(!dial_finished&&rtos_init_semaphore(&dial_finished,1)!=BK_OK)return false;
    return rtos_create_psram_thread(&dial_task,6,"ink_dial",dial_loop,65536,NULL)==BK_OK;
}
static void save_counts(void)
{
    xstat.heard_lines=heard?heard->lines:0;
    xstat.text_lines=story?story->lines:0;
}
/* Caller owns the ADC and a full 20s buffer. An idle follow-up is discarded
 * locally. Retain a short attack/release margin, including weak consonants. */
static int xrecord(uint8_t *pcm,bool again)
{
    codec_t *codec=warm_mic;
    warm_mic=NULL;
    unsigned settle=MIC_WARMUP_FRAMES;
    int result=-1;
    if(codec){
        for(unsigned k=0;k<9&&ring_buffer_get_fill_size(&codec->ring)>=2*FRAME;k++)
            if(!adc_pair_read(codec,pcm))goto done;
        settle=woke?4:1;
    }else{
        codec=os_zalloc(sizeof(*codec));
        if(!codec||!codec_open(codec,true))goto done;
    }
    uint32_t progress=rtos_get_time();
    unsigned used=0;
    voice_gate_t gate={0};
    bool manual=false;
    while(xalive()&&used<CAPTURE_LIMIT){
        if(__atomic_load_n(&closed_early,__ATOMIC_ACQUIRE)){result=0;goto done;}
        if(__atomic_load_n(&finish,__ATOMIC_ACQUIRE)){manual=true;break;}
        if(ring_buffer_get_fill_size(&codec->ring)<2*FRAME){
            if(rtos_get_time()-progress>500)goto done;
            rtos_delay_milliseconds(4);continue;
        }
        if(!adc_pair_read(codec,pcm+used))goto done;
        progress=rtos_get_time();
        if(settle){
            if(--settle==0){
                xphase(again?X_FOLLOW:X_LISTEN);
                publish(again?VOICE_FOLLOW:VOICE_LISTENING);
                board_output(PIN_LED_B,true);
                board_output(PIN_LED_G,false);
            }
            continue;
        }
        unsigned amp=voice_level(&gate,(const int16_t*)(pcm+used),NULL);
        used+=FRAME;
        int event=voice_endpoint(&gate,amp,again?400:350);
        if(event==GATE_TIMEOUT){result=0;goto done;}
        if(event==GATE_SEND)break;
    }
    if(used<PCM_BYTES||cancelled()||(!gate.started&&!manual)){result=0;goto done;}
    if(again&&!gate.started){result=0;goto done;}
    if(gate.started){
        unsigned skip=gate.first>16?(gate.first-16)*FRAME:0;
        unsigned end=(gate.last+10)*FRAME;
        if(used>end)used=end;
        if(skip&&used>skip){used-=skip;memmove(pcm,pcm+skip,used);}
    }
    if(used<PCM_BYTES*4){result=0;goto done;}
    unsigned len=(used+PCM_BYTES-1)/PCM_BYTES*PCM_BYTES;
    memset(pcm+used,0,len-used);
    result=len;
done:
    board_output(PIN_LED_G,true);
    drop_mic(codec);
    woke=false;
    return result;
}
static int xdialog(xclient_t *c)
{
    if(!story)story=psram_zalloc(sizeof(*story));
    if(!heard)heard=psram_zalloc(sizeof(*heard));
    uint8_t *pcm=psram_malloc(CAPTURE_LIMIT);
    int result=VOICE_ERROR;
    if(!story||!heard||!pcm){xfail(14);goto done;}
    bool parallel=dial_available();
    if(!parallel){
        __atomic_store_n(&closed_early,false,__ATOMIC_RELEASE);
        dial_result=xconfig(c);
        if(dial_result!=VOICE_READY){result=dial_result;goto done;}
    }
    for(;;){
        bool again=round_count>0;
        if(parallel){
            dial_client=c;dial_reuse=again;
            __atomic_store_n(&closed_early,false,__ATOMIC_RELEASE);
            __atomic_store_n(&capture_in_progress,true,__ATOMIC_RELEASE);
            if(rtos_set_semaphore(&dial_start)!=BK_OK){
                __atomic_store_n(&capture_in_progress,false,__ATOMIC_RELEASE);
                dial_client=NULL;xfail(39);goto done;
            }
        }
        int len=xrecord(pcm,again);
        if(parallel){
            __atomic_store_n(&capture_in_progress,false,__ATOMIC_RELEASE);
            while(rtos_get_semaphore(&dial_finished,BEKEN_WAIT_FOREVER)!=BK_OK){}
            dial_client=NULL;
        }
        xknown=dial_result==VOICE_READY;
        if(!xknown){
            result=again && story->lines && dial_result==VOICE_ERROR?VOICE_DONE:dial_result;
            goto done;
        }
        if(cancelled())goto done;
        if(len<0){xfail(33);goto done;}
        if(!len){result=again?VOICE_DONE:VOICE_QUIET;goto done;}
        if(!xpreflight_flush(c)){
            if(again && story->lines)result=VOICE_DONE;
            goto done;
        }
        uint32_t process=rtos_get_time();
        signal_stats_t stats;
        if(!speech_filter((int16_t*)pcm,(unsigned)len/2,&stats)){
            result=again?VOICE_DONE:VOICE_QUIET;goto done;
        }
        if(!xalive()){xfail(35);goto done;}
        xclear_story();
        xprogress(CHAT_SENDING);xphase(X_WAIT);publish(VOICE_THINKING);
        xstat.played=xstat.play_samples=xstat.play_fault=0;
        xstat.in_frames=xstat.out_frames=xstat.text_lines=xstat.heard_lines=0;
        elapsed_encode=elapsed_first=0;
        if(!xcmd(c,"\"type\":\"listen\",\"state\":\"start\",\"mode\":\"manual\"")||
           !xopus(c,false,pcm,len)||!xcmd(c,"\"type\":\"listen\",\"state\":\"stop\"")){xfail(35);goto done;}
        last_sent=rtos_get_time();elapsed_encode=last_sent-process;
        mbedtls_platform_zeroize(pcm,CAPTURE_LIMIT);
        if(!xlisten_reply(c))goto done;
        save_counts();
        round_count++;
        if(!xalive()||story->clipped||xstat.error||!wake_can_follow()){
            result=VOICE_DONE;goto done;
        }
        __atomic_store_n(&finish,false,__ATOMIC_RELEASE);
    }
done:
    xwipe(pcm,CAPTURE_LIMIT);
    return result;
}
