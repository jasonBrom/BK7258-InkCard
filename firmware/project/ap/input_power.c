#include "board_io.h"
#include "tag.h"
#include "input_power.h"
#include <os/os.h>
#include <driver/gpio.h>

/* Front view of PCB1: SW3 toward USB is ENC_B (P24, up), away
 * from USB is ENC_A (P23, down). Board net names stay unchanged. */
static const unsigned keys[] = {PIN_LEFT, PIN_RIGHT, PIN_KEY};
static const gpio_id_t wake_pins[] = {PIN_LEFT, PIN_RIGHT, PIN_KEY, PIN_NFC_IRQ, PIN_USB_PRESENT_N};
static beken_semaphore_t wake, key_edge;
/* AP GPIOs stay in input mode for the whole boot. CP wake-source removal
 * disables both input and interrupt in the BK7258 SDK. Never attach these
 * live controls to that path while waiting on an RTOS event. */
static uint32_t key_irqs, key_actions, key_fallback, supply_irqs, battery_actions;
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
    if (next!=front) {
        actions[back]=action;
        back=next;
        __atomic_add_fetch(&key_actions,1u,__ATOMIC_RELAXED);
        if(board_level(PIN_USB_PRESENT_N))__atomic_add_fetch(&battery_actions,1u,__ATOMIC_RELAXED);
    }
    rtos_exit_critical(flags);
    rtos_set_semaphore(&wake);
}

static gpio_int_type_t next_edge(unsigned pin)
{ return board_level(pin) ? GPIO_INT_TYPE_FALLING_EDGE : GPIO_INT_TYPE_RISING_EDGE; }

static void gpio_irq(gpio_id_t pin)
{
    bk_gpio_clear_interrupt(pin);
    bk_gpio_set_interrupt_type(pin, next_edge(pin));
    unsigned input = (unsigned)pin;
    /* A power transition invalidates an NFC write preview just like
     * a field transition, including when the supply comes back. */
    if(input==PIN_NFC_IRQ || input==PIN_USB_PRESENT_N || input==PIN_POWER_GOOD)
        __atomic_add_fetch(&nfc_edges,1u,__ATOMIC_RELEASE);
    if(input==PIN_USB_PRESENT_N)__atomic_add_fetch(&supply_irqs,1u,__ATOMIC_RELAXED);
    if(input==PIN_TF_CD)__atomic_add_fetch(&media_edges,1u,__ATOMIC_RELEASE);
    if (input == PIN_LEFT || input == PIN_RIGHT || input == PIN_KEY) {
        __atomic_add_fetch(&key_irqs,1u,__ATOMIC_RELAXED);
        rtos_set_semaphore(&key_edge);
    }
    rtos_set_semaphore(&wake);
}

/* Change the physical wheel only. Navigation requested over the wire
 * and a two-second centre hold always keep their original meaning. */
static uint32_t wheel_config=800u;
void controls_profile(bool reverse,unsigned hold_ms)
{
    __atomic_store_n(&wheel_config,hold_ms | (reverse?0x10000u:0u),__ATOMIC_RELEASE);
}
static button_t wheel_action(unsigned pin,uint32_t duration)
{
    uint32_t config=__atomic_load_n(&wheel_config,__ATOMIC_ACQUIRE);
    bool held=duration>=(config&0xffffu);
    if(pin==PIN_KEY)return duration>=2000 ? KEY_HOME : held ? KEY_BACK : KEY_OK;
    bool up=(pin==PIN_RIGHT)!=!!(config&0x10000u);
    return up?(held?KEY_SOUND:KEY_PREV):(held?KEY_AUTO:KEY_NEXT);
}

static void key_task(void *unused)
{
    (void)unused;
    key_filter_t filters[3] = {0};
    bool early[3]={false};
    bool check_levels=false, cable=board_level(PIN_USB_PRESENT_N);
    uint32_t epoch=0;
    for (;;) {
        bool settling = false;
        bool holding = false;
        uint32_t now = rtos_get_time();
        bool live=board_level(PIN_USB_PRESENT_N);
        if(cable!=live){
            cable=live;
            /* Also cover an insertion that did not dispatch its IRQ. A
             * duplicate wake coalesces on the binary foreground semaphore. */
            __atomic_add_fetch(&nfc_edges,1u,__ATOMIC_RELEASE);
            rtos_set_semaphore(&wake);
        }
        for (unsigned i = 0; i < 3; ++i) {
            bool held=filters[i].stable;
            bool pressed=!board_level(keys[i]);
            if(check_levels && pressed!=filters[i].raw){
                __atomic_add_fetch(&key_fallback,1u,__ATOMIC_RELAXED);
                /* A missed edge can leave the opposite polarity armed.
                 * Sample it again on the next debounce tick. */
                bk_gpio_set_interrupt_type(keys[i],next_edge(keys[i]));
                bk_gpio_enable_interrupt(keys[i]);
            }
            if(keys[i]==PIN_KEY && pressed && !filters[i].raw && !held){
                uint32_t flags=rtos_enter_critical();
                epoch=flush_epoch;
                rtos_exit_critical(flags);
            }
            if(key_pressed(&filters[i],pressed,now)){
                down[i]=now;
                button_t tap=wheel_action(keys[i],0);
                early[i]=(tap==KEY_OK || tap==KEY_PREV) &&
                    __atomic_load_n(&playing,__ATOMIC_ACQUIRE);
                if(early[i])enqueue(KEY_HOP,epoch);
            }
            if (held && !filters[i].stable) {
                uint32_t duration=now-down[i];
                button_t action=wheel_action(keys[i],duration);
                if(!early[i] || (keys[i]==PIN_KEY && action!=KEY_OK))enqueue(action,epoch);
                early[i]=false;
            }
            if(keys[i]==PIN_KEY && !pressed && !filters[i].stable){
                uint32_t flags=rtos_enter_critical();
                if(wait_up && board_level(PIN_KEY))wait_up=false;
                rtos_exit_critical(flags);
            }
            holding |= filters[i].stable;
            settling |= filters[i].raw != filters[i].stable;
        }
        /* IRQ is the fast path. Even with no edge dispatch a 90 ms flick
         * fits one 48 ms check plus the existing 30 ms debounce. Do not
         * wake the UI, touch the bus or redraw on a guard timeout. */
        check_levels=rtos_get_semaphore(&key_edge,settling?5u:holding?15u:48u)!=BK_OK;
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
bool controls_pending(void)
{
    uint32_t flags=rtos_enter_critical();
    bool waiting=front!=back;
    rtos_exit_critical(flags);
    /* The queue only fills on release. A held wheel should preempt an
     * optional cover too, without consuming the eventual key event. */
    return waiting || !board_level(PIN_LEFT) || !board_level(PIN_RIGHT) || !board_level(PIN_KEY);
}
void controls_flush(void)
{
    uint32_t flags=rtos_enter_critical();
    front=back;
    flush_epoch++;
    wait_up=!board_level(PIN_KEY);
    rtos_exit_critical(flags);
}

energy_stats_t energy_stats(void)
{
    /* Legacy D17 LV counters stay zero. RTOS idle time is not an LV vote. */
    return (energy_stats_t){
        .key_irqs=__atomic_load_n(&key_irqs,__ATOMIC_RELAXED),
        .key_actions=__atomic_load_n(&key_actions,__ATOMIC_RELAXED),
        .key_fallback=__atomic_load_n(&key_fallback,__ATOMIC_RELAXED),
        .supply_irqs=__atomic_load_n(&supply_irqs,__ATOMIC_RELAXED),
        .battery_actions=__atomic_load_n(&battery_actions,__ATOMIC_RELAXED)
    };
}

void controls_notify(void){if(wake)rtos_set_semaphore(&wake);}
void wait_for_event(uint32_t timeout)
{
    /* This timeout belongs only to the display task. A missed CP RTC
     * callback used to hold the sensor lock and I2C off for ~10 seconds
     * across a 3 s BSEC deadline. Keep normal scheduler idle, including
     * during paper pause. The air worker owns its own deadlines. */
    if(timeout)rtos_get_semaphore(&wake,timeout);
}
