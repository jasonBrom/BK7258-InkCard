/* One local, silent hardware check per boot, only on authenticated USB.
 * Leave the EPD, indicators, audio, tag EEPROM and BME worker untouched.
 * Use the same bounded IMU configuration and shutdown as the height view. */
#include <math.h>
#if BADGE_EPD_ENABLE && !defined(BOOK_HOST_TEST)
#include <driver/aon_rtc.h>
#endif
static uint32_t reader_us(void)
{
#if BADGE_EPD_ENABLE && !defined(BOOK_HOST_TEST)
    return (uint32_t)bk_aon_rtc_get_us();
#else
    return (uint32_t)rtos_get_time()*1000u;
#endif
}
typedef struct {
    aux_result_t result;
    elevation_t probe;
    uint32_t started,next,sum;
    bool running;
} aux_check_t;
static aux_check_t aux;
static void aux_end(bool cancel)
{
    aux_result_t *r=&aux.result;
    if(aux.running){
        if(imu_stream_end())r->flags|=64u;
        aux.running=false;
    }
    r->elapsed=(uint32_t)(rtos_get_time()-aux.started);
    r->state=cancel?AUX_CANCEL:AUX_DONE;
    if(!cancel && !board_level(PIN_USB_PRESENT_N)){
        render_clock(true);
        ui_reader_measure(frame,reader_us,r->reader);
        render_clock(false);
        BK_LOGI("ink","AUR=%u,%u,%u,%u,%u,%u,%u\r\n",
           (unsigned)r->reader[0],(unsigned)r->reader[1],(unsigned)r->reader[2],
           (unsigned)r->reader[3],(unsigned)r->reader[4],
           (unsigned)r->reader[5],(unsigned)r->reader[6]);
    }
    if(r->samples)r->mean_mg=(aux.sum+r->samples/2u)/r->samples;
    air_usb_aux_finish(r);
    BK_LOGI("ink","AUX=%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\r\n",
        (unsigned)r->state,(unsigned)r->elapsed,(unsigned)r->flags,(unsigned)r->samples,
        (unsigned)r->misses,(unsigned)r->errors,(unsigned)r->mean_mg,(unsigned)r->peak_dps10,
        (unsigned)r->still,(unsigned)r->moving);
}
static bool aux_step(bool allow)
{
    uint32_t now=rtos_get_time();
    aux_result_t *r=&aux.result;
    if(!aux.running){
        if(!air_usb_aux_begin(allow))return false;
        aux=(aux_check_t){.started=now};
        r->flags=tag_header_check();
        if(!imu_stream_begin()){
            r->errors=1;aux_end(false);return false;
        }
        r->flags|=32u;
        aux.running=true;aux.next=rtos_get_time()+310u;
        return true;
    }
    if(!allow || (uint32_t)(now-aux.started)>=3600u){aux_end(true);return false;}
    if(!badge_due(now,aux.next))return true;
    int16_t a[6];
    int got=imu_stream_next(a);
    if(got>0){
        height_axes(&aux.probe,a,now);
        if(aux.probe.imu_mode==IMU_STILL)r->still++;
        if(aux.probe.imu_mode==IMU_MOVING)r->moving++;
        float g2=0,w2=0;
        for(unsigned i=0;i<3;i++){
            g2+=(float)a[i]*a[i];w2+=(float)a[i+3]*a[i+3];
        }
        aux.sum+=(uint32_t)(sqrtf(g2)*(1000.f/4096.f)+.5f);
        unsigned spin=(unsigned)(sqrtf(w2)*(10.f/16.f)+.5f);
        if(spin>r->peak_dps10)r->peak_dps10=spin;
        r->samples++;
    }else if(!got)r->misses++;
    else r->errors++;
    aux.next=rtos_get_time()+42u;
    if(r->samples>=32 || r->errors>=3 || r->misses>=32)aux_end(false);
    return aux.running;
}
