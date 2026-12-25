#include "input_power.h"
#include "board_io.h"
#include "tag.h"
#include <os/os.h>
#include <driver/gpio.h>
#include <assert.h>
#include <stdio.h>
#include <setjmp.h>

/* Intentionally do not link PM wake-source calls, monitor locks or I2C
 * teardown here. On this SDK unregister disables input + IRQ. An idle
 * foreground task must not change ownership of any of these pins. */
static bool plugged;
static const unsigned expected[]={PIN_LEFT,PIN_RIGHT,PIN_KEY,PIN_NFC_IRQ,PIN_USB_PRESENT_N};
static bool inputs[50], irqs[50];
static unsigned polarity[50],missing_at;
static bool loss_test;
static beken_semaphore_t *foreground;
static unsigned wakes, slept;
static void (*worker)(void *);
static void (*detect)(gpio_id_t);
static jmp_buf complete;
static unsigned contact,elapsed,duration;
static bool testing,play,hop_seen;
static unsigned flush_stage;
static uint32_t ticks=500,last_wait;

unsigned rtos_get_time(void){return testing ? elapsed : ticks;}
bool board_level(unsigned pin){
    assert(pin<50 && inputs[pin]);
    if(loss_test && pin==contact)return elapsed<missing_at || elapsed>=missing_at+duration;
    if(testing && pin==contact)return elapsed>=duration;
    return pin==PIN_USB_PRESENT_N ? !plugged : true;
}
void board_input(unsigned p){assert(p<50 && !inputs[p]);inputs[p]=true;}
int bk_gpio_clear_interrupt(gpio_id_t p){(void)p;return 0;}
int bk_gpio_set_interrupt_type(gpio_id_t p,gpio_int_type_t e){polarity[p]=e;return 0;}
int bk_gpio_register_isr(gpio_id_t p,void(*cb)(gpio_id_t)){if(p==PIN_TF_CD)detect=cb;return 0;}
int bk_gpio_enable_interrupt(gpio_id_t p){assert(inputs[p]);irqs[p]=true;return 0;}
int rtos_init_semaphore(beken_semaphore_t *s,unsigned n){
    assert(n==1);
    if(!foreground)foreground=s;
    *s=s;return 0;
}
static bool inverted;
int rtos_get_semaphore(beken_semaphore_t *s,unsigned t){
    if(loss_test){
        assert(s!=foreground && t>0 && t<=48u);
        if(elapsed>=missing_at+duration+85u)longjmp(complete,1);
        if(contact==PIN_USB_PRESENT_N && elapsed+t>=missing_at)plugged=true;
        elapsed+=t;return -1;
    }
    if(!testing && t){
        assert(s==foreground);last_wait=t;ticks+=t;slept++;
    }
    if(testing){
        if(elapsed==duration+30)longjmp(complete,1);
        if((flush_stage==1 && !elapsed) || (flush_stage==2 && elapsed==30) ||
           (flush_stage==3 && elapsed==duration))controls_flush();
        if(play && contact!=(inverted?PIN_RIGHT:PIN_LEFT) && elapsed==30){
            assert(controls_read()==KEY_HOP && !hop_seen);hop_seen=true;
        }
        assert(controls_read()==KEY_NONE);
        elapsed=elapsed==0 ? 30 : elapsed==30 ? duration : duration+30;
    }
    return -1;
}
int rtos_set_semaphore(beken_semaphore_t *s){if(s==foreground)wakes++;return 0;}
uint32_t rtos_enter_critical(void){return 0;}
void rtos_exit_critical(uint32_t f){(void)f;}
int rtos_create_thread(beken_thread_t*t,unsigned p,const char*n,void(*fn)(void*),unsigned sz,void*a)
{(void)t;(void)p;(void)n;worker=fn;(void)sz;(void)a;return 0;}
/* Exercise the real polling loop from raw active-low pin to event.
 * The two 30 ms debounce intervals cancel in the measured hold time. */
static void press(unsigned gpio,unsigned ms,button_t expected_key){
    contact=gpio;elapsed=0;duration=ms;testing=true;hop_seen=false;
    if(!setjmp(complete))worker(NULL);
    testing=false;
    assert(hop_seen==(play && contact!=(inverted?PIN_RIGHT:PIN_LEFT)));
    assert(controls_pending()==(expected_key!=KEY_NONE));
    assert(controls_read()==expected_key && controls_read()==KEY_NONE);
    assert(!controls_pending());
}
/* No interrupt at either edge. Sweep every alignment against the 48 ms
 * guard. Inject a short bounce, a regular flick and a held contact. */
static void lost(unsigned pin,unsigned start,unsigned span,button_t expected_key)
{
    contact=pin;missing_at=start;duration=span;elapsed=0;testing=loss_test=true;
    if(!setjmp(complete))worker(NULL);
    testing=loss_test=false;
    assert(controls_pending()==(expected_key!=KEY_NONE));
    assert(controls_read()==expected_key && controls_read()==KEY_NONE);
    assert(!controls_pending());
    assert(irqs[pin]);
    if(pin!=PIN_USB_PRESENT_N)assert(polarity[pin]==GPIO_INT_TYPE_FALLING_EDGE);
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
    controls_profile(true,600);inverted=true;
    press(24,599,KEY_NEXT);press(23,599,KEY_PREV);
    press(24,600,KEY_AUTO);press(23,600,KEY_SOUND);
    press(25,599,KEY_OK);press(25,600,KEY_BACK);press(25,2000,KEY_HOME);
    controls_play(true);play=true;
    press(24,90,KEY_NEXT);press(23,90,KEY_NONE);press(25,90,KEY_NONE);
    controls_play(false);play=false;
    controls_profile(false,1100);inverted=false;
    press(24,1099,KEY_PREV);press(23,1100,KEY_AUTO);
    press(25,1099,KEY_OK);press(25,1100,KEY_BACK);press(25,2000,KEY_HOME);
    controls_profile(false,800);
    puts("PASS physical wheel reverse, short/long thresholds and fixed two-second home");
    ticks=UINT32_MAX-125;
    wait_for_event(0);assert(!slept);
    for(unsigned i=0;i<10000u;i++){
        unsigned ms=(i%3==0)?12000u:(i%3==1)?30000u:150u;
        uint32_t before=ticks;
        wait_for_event(ms);
        assert(last_wait==ms && (uint32_t)(ticks-before)==ms);
        for(unsigned j=0;j<sizeof expected/sizeof *expected;j++){
            unsigned p=expected[j];assert(inputs[p] && irqs[p]);
        }
    }
    assert(slept==10000u);
    for(unsigned i=1;i<=48;i++){
        lost(24,i,90,KEY_PREV);lost(23,i,90,KEY_NEXT);lost(25,i,90,KEY_OK);
        lost(25,i,14,KEY_NONE);lost(25,i,2100,KEY_HOME);
    }
    unsigned old=wakes;
    lost(PIN_USB_PRESENT_N,13,250,KEY_NONE);
    assert(plugged && wakes>old);
    detect(24);detect(24);
    energy_stats_t p=energy_stats();
    assert(!p.votes && !p.rtc_events && !p.voted_ms && !p.refused);
    assert(p.key_irqs==2 && p.supply_irqs==1 && p.key_fallback>=48u*6 &&
           p.key_actions>0 && p.battery_actions==p.key_actions);
    press(25,90,KEY_OK);
    assert(energy_stats().battery_actions==p.battery_actions);
    puts("PASS 10000 tickless waits retain input ownership, all 48 missing-IRQ phases, bounce, home and USB fallback");
}
