/* Half-duplex direct XiaoZhi playback. Only the voice worker touches the
 * decoder/DMA. The UI can change the preference without owning audio. */
static bool speaker_muted;
bool voice_speaker_enabled(void){
    return !__atomic_load_n(&speaker_muted,__ATOMIC_ACQUIRE);
}
void voice_toggle_speaker(void){
    __atomic_store_n(&speaker_muted,voice_speaker_enabled(),__ATOMIC_RELEASE);
}
typedef struct {
    OpusDecoder *dec;
    unsigned size;
    codec_t *dac;
    bool disabled;
} xspeaker_t;

static void xspeaker_close(xspeaker_t *s,bool drain)
{
    if(s->dac){
        if(drain){
            uint32_t since=rtos_get_time();
            while(!cancelled() && voice_speaker_enabled()){
                if(!ring_buffer_get_fill_size(&s->dac->ring)){
                    rtos_delay_milliseconds(10);
                    break;
                }
                if(rtos_get_time()-since>=240){xstat.play_fault=3;break;}
                rtos_delay_milliseconds(4);
            }
        }
        /* Mute the amp before releasing DMA or starting a follow-up. */
        codec_close(s->dac);
        mbedtls_platform_zeroize(s->dac,sizeof(*s->dac));
        os_free(s->dac);
        s->dac=NULL;
    }
    xwipe(s->dec,s->size);
    s->dec=NULL;
}

static void xspeaker_feed(xspeaker_t *s,xclient_t *c,unsigned n)
{
    if(s->disabled||cancelled())return;
    if(!voice_speaker_enabled()){
        xspeaker_close(s,false);
        return;
    }
    const unsigned char *p=(const unsigned char*)c->buf;
    unsigned h=c->mqtt?0:c->protocol==2?16:c->protocol==3?4:0;
    if(n<=h||n>h+X_AUDIO||
       (h==16&&(xbe16(p)!=2||xbe16(p+2)||xbe32(p+12)!=n-h))||
       (h==4&&(p[0]||xbe16(p+2)!=n-h))){
        xstat.play_fault=1;
        return;
    }
    if(!s->dec){
        s->size=opus_decoder_get_size(1);
        s->dec=psram_malloc(s->size);
        if(!s->dec||opus_decoder_init(s->dec,SAMPLE_RATE,1)){
            xstat.play_fault=2;goto fail;
        }
    }
    int16_t pcm[1920]; /* at most 120 ms at the DAC's 16 kHz */
    int count=opus_decode(s->dec,p+h,n-h,pcm,1920,0);
    if(count<=0||count>1920){
        xstat.play_fault=1;
        goto wipe;
    }
    if(cancelled()||!voice_speaker_enabled())goto abort_output;
    if(!s->dac){
        s->dac=os_zalloc(sizeof(*s->dac));
        if(!s->dac||!codec_open(s->dac,false))goto io_fault;
        if(voice_state()!=VOICE_TEXT)publish(VOICE_PLAYING);
    }
    /* Leave headroom for synthesized speech. Do not change music gain. */
    for(int i=0;i<count;i++)pcm[i]=(int16_t)((int)pcm[i]*2/3);
    uint32_t since=rtos_get_time();
    unsigned offset=0,bytes=(unsigned)count*sizeof(int16_t);
    while(offset<bytes){
        if(cancelled()||!voice_speaker_enabled())goto abort_output;
        if(rtos_get_time()-since>=600)goto io_fault;
        unsigned chunk=bytes-offset;
        if(chunk>FRAME)chunk=FRAME;
        if(ring_buffer_get_free_size(&s->dac->ring)<chunk+8){
            rtos_delay_milliseconds(3);
            continue;
        }
        if(ring_buffer_write(&s->dac->ring,(uint8_t*)pcm+offset,chunk)!=chunk)goto io_fault;
        offset+=chunk;
    }
    xstat.played++;
    xstat.play_samples+=(unsigned)count;
wipe:
    mbedtls_platform_zeroize(pcm,sizeof pcm);
    return;
io_fault:
    if(!cancelled()){
        xstat.play_fault=3;
        s->disabled=true;
    }
abort_output:
    mbedtls_platform_zeroize(pcm,sizeof pcm);
    xspeaker_close(s,false);
    return;
fail:
    s->disabled=true;
    xspeaker_close(s,false);
}
