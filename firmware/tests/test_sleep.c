#include "input_power.h"
#include "board_io.h"
#include "tag.h"
#include <os/os.h>
#include <driver/gpio.h>
#include <driver/pm_ap_core.h>
#include <assert.h>
#include <stdio.h>
#include <setjmp.h>

static bool locked;
static uint32_t window=UINT32_MAX;
uint32_t monitor_sleep_lock(uint32_t ms){assert(!locked);locked=true;return window<ms?window:ms;}
void monitor_sleep_unlock(void){assert(locked);locked=false;}
static bool plugged, fail_rtc, insert_during_setup;
static unsigned registered, cleaned, fail_at, voted, released, resumed, alarms, alarm_cleanup;
static const unsigned expected[]={PIN_LEFT,PIN_RIGHT,PIN_KEY,PIN_NFC_IRQ,PIN_USB_PRESENT_N};
static void (*worker)(void *);
static void (*detect)(gpio_id_t);
static jmp_buf complete;
static unsigned contact,elapsed,duration;
static bool testing,play,hop_seen;
static unsigned flush_stage;
static uint32_t ticks=500,last_wait;
static pm_ap_rtc_info_t active_rtc;
unsigned rtos_get_time(void){return testing ? elapsed : ticks;}
bool board_level(unsigned pin){
    if(testing && pin==contact)return elapsed>=duration;
    return pin==PIN_USB_PRESENT_N ? !plugged : true;
}
void board_input(unsigned p){(void)p;}
int bk_gpio_clear_interrupt(gpio_id_t p){(void)p;return 0;}
int bk_gpio_set_interrupt_type(gpio_id_t p,gpio_int_type_t e){(void)p;(void)e;return 0;}
int bk_gpio_register_isr(gpio_id_t p,void(*cb)(gpio_id_t)){if(p==PIN_TF_CD)detect=cb;return 0;}
int bk_gpio_enable_interrupt(gpio_id_t p){(void)p;return 0;}
int bk_gpio_register_wakeup_source(gpio_id_t p,gpio_int_type_t e)
{(void)e;assert(p==expected[registered]);if(registered==fail_at)return -1;registered++;return 0;}
int bk_gpio_unregister_wakeup_source(gpio_id_t p){assert(p==expected[registered-1-cleaned]);cleaned++;return 0;}
int rtos_init_semaphore(beken_semaphore_t *s,unsigned n){(void)n;*s=s;return 0;}
int rtos_get_semaphore(beken_semaphore_t *s,unsigned t){
    (void)s;
    if(!testing && t){
        last_wait=t;
        if(t>=200u && voted){assert(locked);active_rtc.callback(PM_MODE_LOW_VOLTAGE,0,NULL);}
        else assert(!locked);
        ticks+=t;
    }
    if(testing){
        if(elapsed==duration+30)longjmp(complete,1);
        if((flush_stage==1 && !elapsed) || (flush_stage==2 && elapsed==30) ||
           (flush_stage==3 && elapsed==duration))controls_flush();
        if(play && contact!=PIN_LEFT && elapsed==30){
            assert(controls_read()==KEY_HOP && !hop_seen);hop_seen=true;
        }
        assert(controls_read()==KEY_NONE);
        elapsed=elapsed==0 ? 30 : elapsed==30 ? duration : duration+30;
    }
    return -1;
}
int rtos_set_semaphore(beken_semaphore_t *s){(void)s;return 0;}
uint32_t rtos_enter_critical(void){return 0;}
void rtos_exit_critical(uint32_t f){(void)f;}
int rtos_create_thread(beken_thread_t*t,unsigned p,const char*n,void(*fn)(void*),unsigned sz,void*a)
{(void)t;(void)p;(void)n;worker=fn;(void)sz;(void)a;return 0;}
int bk_pm_ap_rtc_regsiter_wakeup(pm_sleep_mode_e m,pm_ap_rtc_info_t *a)
{(void)m;assert(a->period_cnt==1);alarms++;active_rtc=*a;if(insert_during_setup)plugged=true;return fail_rtc?-1:0;}
int bk_pm_ap_rtc_unregsiter_wakeup(pm_sleep_mode_e m){(void)m;alarm_cleanup++;return 0;}
int bk_i2c_deinit(unsigned id){(void)id;released++;return 0;}
void sensors_start(void){resumed++;}
int bk_pm_module_vote_sleep_ctrl(unsigned module,unsigned state,unsigned t)
{(void)module;(void)t; if(state){assert(!plugged && registered==5);voted++;}return 0;}
int bk_pm_ap_sleep_mode_set(pm_sleep_mode_e m){(void)m;return 0;}
static void reset(void)
{registered=cleaned=voted=released=resumed=alarms=alarm_cleanup=0;fail_at=99;plugged=fail_rtc=insert_during_setup=false;}
/* Exercise the real polling loop from raw active-low pin to event.
 * The two 30 ms debounce intervals cancel in the measured hold time. */
static void press(unsigned gpio,unsigned ms,button_t expected_key){
    contact=gpio;elapsed=0;duration=ms;testing=true;hop_seen=false;
    if(!setjmp(complete))worker(NULL);
    testing=false;
    assert(hop_seen==(play && contact!=PIN_LEFT));
    assert(controls_read()==expected_key && controls_read()==KEY_NONE);
}
int main(void)
{
    assert(controls_start() && worker && detect);
    uint32_t epoch=card_change_count();
    detect(PIN_TF_CD);detect(PIN_TF_CD);
    assert(card_change_count()-epoch==2);
    epoch=nfc_field_epoch();
    detect(PIN_NFC_IRQ);detect(PIN_USB_PRESENT_N);detect(PIN_POWER_GOOD);
    assert(nfc_field_epoch()==epoch+3);
    for(flush_stage=1;flush_stage<=3;flush_stage++){
        press(25,110,KEY_NONE);
        press(25,850,KEY_BACK);
    }
    flush_stage=0;
    press(25,110,KEY_OK);
    puts("PASS confirmation rejects presses already in progress at screen completion, long holds cancel, tag supply epoch");
    press(24,90,KEY_PREV);press(23,90,KEY_NEXT);
    press(24,799,KEY_PREV);press(23,799,KEY_NEXT);
    press(24,800,KEY_SOUND);press(23,800,KEY_AUTO);
    press(24,2010,KEY_SOUND);press(23,2010,KEY_AUTO);
    press(25,90,KEY_OK);press(25,799,KEY_OK);press(25,800,KEY_BACK);
    press(25,1999,KEY_BACK);press(25,2000,KEY_HOME);
    puts("PASS SW3 release: P24 up prev/sound, P23 down next/auto, P25 OK/back/home, 799/800 and 1999/2000 ms");

    controls_play(true);play=true;
    press(24,90,KEY_NONE);press(24,1200,KEY_NONE);
    press(23,100,KEY_NEXT);press(23,810,KEY_AUTO);
    press(25,90,KEY_NONE);press(25,799,KEY_NONE);
    press(25,800,KEY_BACK);press(25,2000,KEY_HOME);
    controls_play(false);play=false;
    press(25,90,KEY_OK);press(24,90,KEY_PREV);
    puts("PASS game press at debounce, no duplicate release, pause, cancel, hold, return to navigation");
    reset();wait_for_event(300000);assert(voted==1 && cleaned==5 && alarm_cleanup==1 && resumed==1);
    energy_stats_t p=energy_stats();
    assert(p.votes==1 && p.rtc_events==1 && p.voted_ms==300000 && !p.refused);
    reset();ticks=UINT32_MAX-500;wait_for_event(30000);
    p=energy_stats();assert(p.votes==2 && p.last_ms==30000 && p.longest_ms==300000 && p.voted_ms==330000);
    reset();insert_during_setup=true;wait_for_event(300000);assert(!voted && cleaned==5 && resumed==released);
    reset();fail_at=3;wait_for_event(300000);assert(!voted && cleaned==3 && !released);
    reset();fail_rtc=true;wait_for_event(300000);assert(!voted && cleaned==5 && !alarm_cleanup);
    p=energy_stats();assert(p.refused==3 && p.voted_ms==330000 && last_wait==60 && !locked);
    reset();plugged=true;wait_for_event(300000);assert(!registered && !alarms);
    reset();wait_for_event(40);assert(!registered && !voted);
    reset();window=15;wait_for_event(300000);assert(!registered && !locked && !voted);
    reset();window=0;wait_for_event(300000);assert(!registered && !locked && !voted);
    puts("PASS sleep adapter: five wake pins, RTC, USB insertion during preparation, partial registration rollback, RTC failure, USB debug and short wait");
}
