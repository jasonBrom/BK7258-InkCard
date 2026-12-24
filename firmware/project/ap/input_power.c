#include "board_io.h"
#include "tag.h"
#include "monitor.h"
#include "input_power.h"
#include <os/os.h>
#include <driver/gpio.h>
#include <driver/i2c.h>
#include <driver/pm_ap_core.h>
#include <modules/pm.h>

/* Front view of PCB1: SW3 toward USB is ENC_B (P24, up), away
 * from USB is ENC_A (P23, down). Board net names stay unchanged. */
static const unsigned keys[] = {PIN_LEFT, PIN_RIGHT, PIN_KEY};
static const gpio_id_t wake_pins[] = {PIN_LEFT, PIN_RIGHT, PIN_KEY, PIN_NFC_IRQ, PIN_USB_PRESENT_N};
static beken_semaphore_t wake, key_edge;
static unsigned activity;
static uint32_t last_edge;
static button_t actions[16];
static unsigned front, back;
/* Approval pages flush after BUSY releases. A center press that began
 * while the old screen was still visible must not become confirmation
 * when released. Long holds can always cancel or return home. */
static uint32_t flush_epoch;
static bool wait_up;
static uint32_t down[3];
/* Remember both edges even if a card is swapped during a long EPD paint. */
static uint32_t media_edges,nfc_edges;
uint32_t nfc_field_epoch(void){return __atomic_load_n(&nfc_edges,__ATOMIC_ACQUIRE);}
uint32_t card_change_count(void){return __atomic_load_n(&media_edges,__ATOMIC_ACQUIRE);}
static bool playing;
void controls_play(bool active){__atomic_store_n(&playing,active,__ATOMIC_RELEASE);}
static void enqueue(button_t action,uint32_t epoch)
{
    uint32_t flags=rtos_enter_critical();
    if(action==KEY_OK && (wait_up || epoch!=flush_epoch)){
        rtos_exit_critical(flags);
        return;
    }
    unsigned next=(back+1)%16;
    if (action==KEY_HOME) front=back;
    if (next!=front) { actions[back]=action; back=next; }
    rtos_exit_critical(flags);
    rtos_set_semaphore(&wake);
}

static gpio_int_type_t next_edge(unsigned pin)
{ return board_level(pin) ? GPIO_INT_TYPE_FALLING_EDGE : GPIO_INT_TYPE_RISING_EDGE; }

static void gpio_irq(gpio_id_t pin)
{
    bk_gpio_clear_interrupt(pin);
    bk_gpio_set_interrupt_type(pin, next_edge(pin));
    __atomic_add_fetch(&activity, 1u, __ATOMIC_RELEASE);
    unsigned input = (unsigned)pin;
    /* A power transition invalidates an NFC write preview just like
     * a field transition, including when the supply comes back. */
    if(input==PIN_NFC_IRQ || input==PIN_USB_PRESENT_N || input==PIN_POWER_GOOD)
        __atomic_add_fetch(&nfc_edges,1u,__ATOMIC_RELEASE);
    if(input==PIN_TF_CD)__atomic_add_fetch(&media_edges,1u,__ATOMIC_RELEASE);
    if (input == PIN_LEFT || input == PIN_RIGHT || input == PIN_KEY) {
        __atomic_store_n(&last_edge, (uint32_t)rtos_get_time(), __ATOMIC_RELEASE);
        rtos_set_semaphore(&key_edge);
    }
    rtos_set_semaphore(&wake);
}

static button_t wheel_action(unsigned pin,uint32_t duration)
{
    if(pin==PIN_RIGHT)return duration>=800 ? KEY_SOUND : KEY_PREV; /* up */
    if(pin==PIN_LEFT)return duration>=800 ? KEY_AUTO : KEY_NEXT;  /* down */
    return duration>=2000 ? KEY_HOME : duration>=800 ? KEY_BACK : KEY_OK;
}

static void key_task(void *unused)
{
    (void)unused;
    key_filter_t filters[3] = {0};
    bool early[3]={false};
    uint32_t epoch=0;
    for (;;) {
        bool settling = false;
        uint32_t now = rtos_get_time();
        for (unsigned i = 0; i < 3; ++i) {
            bool held=filters[i].stable;
            bool pressed=!board_level(keys[i]);
            if(keys[i]==PIN_KEY && pressed && !filters[i].raw && !held){
                uint32_t flags=rtos_enter_critical();
                epoch=flush_epoch;
                rtos_exit_critical(flags);
            }
            if(key_pressed(&filters[i],pressed,now)){
                down[i]=now;
                early[i]=keys[i]!=PIN_LEFT && __atomic_load_n(&playing,__ATOMIC_ACQUIRE);
                if(early[i])enqueue(KEY_HOP,epoch);
            }
            if (held && !filters[i].stable) {
                uint32_t duration=now-down[i];
                if(!early[i] || (keys[i]==PIN_KEY && duration>=800))
                    enqueue(wheel_action(keys[i],duration),epoch);
                early[i]=false;
            }
            if(keys[i]==PIN_KEY && !pressed && !filters[i].stable){
                uint32_t flags=rtos_enter_critical();
                if(wait_up && board_level(PIN_KEY))wait_up=false;
                rtos_exit_critical(flags);
            }
            settling |= filters[i].raw != filters[i].stable;
        }
        rtos_get_semaphore(&key_edge, settling ? 5 : BEKEN_NEVER_TIMEOUT);
    }
}

bool controls_start(void)
{
    if (rtos_init_semaphore(&wake, 1) != BK_OK || rtos_init_semaphore(&key_edge, 1) != BK_OK)
        return false;
    for (unsigned i = 0; i < sizeof(wake_pins)/sizeof(wake_pins[0]); ++i) {
        gpio_id_t pin = wake_pins[i];
        board_input(pin);
        if (bk_gpio_register_isr(pin, gpio_irq) != BK_OK ||
            bk_gpio_set_interrupt_type(pin, next_edge(pin)) != BK_OK ||
            bk_gpio_enable_interrupt(pin) != BK_OK) return false;
    }
    /* CHARGE_N, PG and card detect also update the live status while awake. */
    const gpio_id_t status[] = {PIN_CHARGE_N, PIN_POWER_GOOD, PIN_TF_CD};
    for (unsigned i = 0; i < 3; ++i) {
        gpio_id_t pin = status[i];
        board_input(pin);
        if (bk_gpio_register_isr(pin, gpio_irq) != BK_OK ||
            bk_gpio_set_interrupt_type(pin, next_edge(pin)) != BK_OK ||
            bk_gpio_enable_interrupt(pin) != BK_OK) return false;
    }
    beken_thread_t thread = NULL;
    return rtos_create_thread(&thread, 4, "pcb1_keys", key_task, 3072, NULL) == BK_OK;
}

button_t controls_read(void)
{
    uint32_t flags=rtos_enter_critical();
    button_t key=KEY_NONE;
    if (front!=back) { key=actions[front]; front=(front+1)%16; }
    rtos_exit_critical(flags);
    return key;
}
void controls_flush(void)
{
    uint32_t flags=rtos_enter_critical();
    front=back;
    flush_epoch++;
    wait_up=!board_level(PIN_KEY);
    rtos_exit_critical(flags);
}

static energy_stats_t idle_stats;
static uint32_t rtc_events;
energy_stats_t energy_stats(void)
{
    energy_stats_t sample=idle_stats; /* single foreground owner */
    sample.rtc_events=__atomic_load_n(&rtc_events,__ATOMIC_RELAXED);
    return sample;
}

static bk_err_t rtc_event(pm_sleep_mode_e mode, pm_wakeup_source_e source, void *arg)
{
    (void)mode; (void)source; (void)arg;
    __atomic_add_fetch(&rtc_events,1u,__ATOMIC_RELAXED);
    rtos_set_semaphore(&wake);
    return BK_OK;
}

void controls_notify(void){if(wake)rtos_set_semaphore(&wake);}
void wait_for_event(uint32_t timeout)
{
    if (timeout == 0) return;
    if (rtos_get_semaphore(&wake, 0) == BK_OK) return;
    if (timeout < 200 || !board_level(PIN_USB_PRESENT_N) ||
        (uint32_t)(rtos_get_time() - __atomic_load_n(&last_edge, __ATOMIC_ACQUIRE)) < 60) {
        /* Service debounce before allowing the longer battery sleep. */
        if (board_level(PIN_USB_PRESENT_N) && timeout > 60) timeout = 60;
        rtos_get_semaphore(&wake, timeout);
        return;
    }
    /* Keep the sensor worker off I2C until it has been reinitialized. */
    timeout=monitor_sleep_lock(timeout);
    if(timeout<200u){
        monitor_sleep_unlock();
        rtos_get_semaphore(&wake,timeout?timeout:15u);
        return;
    }
    unsigned before = __atomic_load_n(&activity, __ATOMIC_ACQUIRE);
    unsigned registered = 0;
    unsigned count = sizeof(wake_pins)/sizeof(wake_pins[0]);
    for (; registered < count; ++registered) {
        gpio_id_t pin = wake_pins[registered];
        if (bk_gpio_register_wakeup_source(pin, next_edge(pin)) != BK_OK) break;
    }
    pm_ap_rtc_info_t alarm = {.period_tick=timeout, .period_cnt=1, .callback=rtc_event};
    bool rtc = bk_pm_ap_rtc_regsiter_wakeup(PM_MODE_LOW_VOLTAGE, &alarm) == BK_OK;
    bool released = false, voted = false;
    if (registered == count && rtc) {
        released = bk_i2c_deinit(I2C_ID_0) == BK_OK;
        if (released && can_vote_sleep(!board_level(PIN_USB_PRESENT_N), true, rtc,
                before == __atomic_load_n(&activity, __ATOMIC_ACQUIRE)))
            voted = bk_pm_module_vote_sleep_ctrl(PM_SLEEP_MODULE_NAME_APP, 1, 0) == BK_OK;
    }
    if (voted) {
        uint32_t started=rtos_get_time();
        rtos_get_semaphore(&wake, timeout);
        uint32_t elapsed=(uint32_t)(rtos_get_time()-started);
        idle_stats.votes++;idle_stats.voted_ms+=elapsed;idle_stats.last_ms=elapsed;
        if(elapsed>idle_stats.longest_ms)idle_stats.longest_ms=elapsed;
        bk_pm_ap_sleep_mode_set(PM_MODE_DEFAULT);
        bk_pm_module_vote_sleep_ctrl(PM_SLEEP_MODULE_NAME_APP, 0, 0);
    }
    if (released) sensors_start();
    monitor_sleep_unlock();
    if (rtc) bk_pm_ap_rtc_unregsiter_wakeup(PM_MODE_LOW_VOLTAGE);
    while (registered) bk_gpio_unregister_wakeup_source(wake_pins[--registered]);
    if(!voted){
        /* An edge/USB insertion can race alarm setup. Give back I2C
         * before retrying; never block it for the full paper timeout. */
        idle_stats.refused++;
        rtos_get_semaphore(&wake,60u);
    }
}
