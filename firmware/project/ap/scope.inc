/* USB only. The paired PC must start a session. If the browser or bridge
 * goes away its lease expires. Raw samples never leave the board. */
#include "spectrum.h"
static uint8_t scope_key[32];
static uint32_t scope_ping;
static bool scope_live;
static unsigned scope_mode;
static void scope_heartbeat(bool stop)
{
    uint32_t f=rtos_enter_critical();
    if(scope_live){
        if(stop)__atomic_store_n(&cancel,true,__ATOMIC_RELEASE);
        else __atomic_store_n(&scope_ping,rtos_get_time(),__ATOMIC_RELEASE);
    }
    rtos_exit_critical(f);
}
static bool scope_emit(mbedtls_gcm_context *gcm,uint8_t *data,unsigned seq)
{
    uint8_t nonce[12]={'F'},wire[FFT_PACKET+16];
    uint32_t now=htonl(rtos_get_time()),n=htonl(seq);
    memcpy(nonce+8,&n,4);memcpy(data+12,&now,4);
    if(mbedtls_gcm_crypt_and_tag(gcm,MBEDTLS_GCM_ENCRYPT,FFT_PACKET,nonce,12,
        NULL,0,data,wire,16,wire+FFT_PACKET))return false;
    static const char hex[]="0123456789abcdef";
    for(unsigned i=0;i<5;i++){
        char line[65];
        for(unsigned k=0;k<32;k++){
            uint8_t x=wire[32*i+k];line[2*k]=hex[x>>4];line[2*k+1]=hex[x&15];
        }
        line[64]=0;
        LOGM("IKF%u.%u=%s\r\n",seq,i,line);
        rtos_delay_milliseconds(5);
    }
    return true;
}
static unsigned scope_capture(void)
{
    unsigned mode=scope_mode;
    bool stereo=mode!=INPUT_OLD;
    unsigned bytes=stereo?FRAME*2:FRAME;
    spectrum_t *fft=psram_malloc(sizeof(*fft)*(1+stereo));
    codec_t *c=os_zalloc(sizeof(*c));
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    unsigned result=4,seq=0;
    bool tried=false;
    if(!c||!fft || mbedtls_gcm_setkey(&gcm,MBEDTLS_CIPHER_ID_AES,scope_key,256))goto done;
    spectrum_init(fft);
    if(stereo)spectrum_init(fft+1);
    result=9;
    int16_t frame[FRAME] __attribute__((aligned(4)));
    uint8_t packet[FFT_PACKET],other[FFT_PACKET];
    tried=true;
    if(!codec_profile(c,true,SAMPLE_RATE,mode))goto done;
    unsigned settle=MIC_WARMUP_FRAMES;
    uint32_t start=rtos_get_time(),last=start;
    while(!cancelled()){
        uint32_t now=rtos_get_time();
        if(now-__atomic_load_n(&scope_ping,__ATOMIC_ACQUIRE)>5000 || now-start>=600000){
            result=5;break;
        }
        if(ring_buffer_get_fill_size(&c->ring)<bytes){
            if(now-last>=700)break;
            rtos_delay_milliseconds(4);continue;
        }
        if(ring_buffer_read(&c->ring,(uint8_t*)frame,bytes)!=bytes)break;
        last=now;
        if(settle){settle--;continue;}
        for(unsigned j=0;j<FRAME/2;j++){
            unsigned slot=mode==INPUT_RIGHT?1:0;
            int16_t x=stereo?frame[2*j+slot]:frame[j];
            int ready=spectrum_push(fft,x,packet);
            if(stereo && spectrum_push(fft+1,frame[2*j+(1-slot)],other)!=ready)goto done;
            if(!ready)continue;
            /* Keep 160-byte wire size. Use DC and top fields for the
             * opposite channel RMS and 1/2 kHz bars, no waveform. */
            if(stereo){
                memcpy(packet+8,other,2);
                packet[10]=other[16+15];packet[11]=other[16+31];
            }
            if(!scope_emit(&gcm,packet,++seq))goto done;
        }
    }
    ink_wipe(frame,sizeof(frame));
done:
    if(tried)codec_close(c);
    if(c){ink_wipe(c,sizeof(*c));os_free(c);}
    if(fft){ink_wipe(fft,sizeof(*fft)*(1+stereo));psram_free(fft);}
    mbedtls_gcm_free(&gcm);
    ink_wipe(scope_key,sizeof(scope_key));
    LOGM("IKEND frames=%u\r\n",seq);
    return result;
}
