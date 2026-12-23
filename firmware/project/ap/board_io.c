#include "board_io.h"
#include <os/os.h>
#include <driver/gpio.h>
#include <driver/aon_rtc.h>
#include <driver/pwm.h>
#include <driver/sd_card.h>
#include <modules/pm.h>
#include <driver/sdio_host_types.h>
#include "gpio_driver.h"

void board_output(unsigned pin, bool high)
{
    gpio_dev_unmap(pin);
    bk_gpio_disable_input(pin);
    bk_gpio_disable_pull(pin);
    bk_gpio_set_output_value(pin, high);
    bk_gpio_enable_output(pin);
}

void board_input(unsigned pin)
{
    gpio_dev_unmap(pin);
    bk_gpio_disable_output(pin);
    bk_gpio_disable_pull(pin);
    bk_gpio_enable_input(pin);
}

bool board_level(unsigned pin) { return bk_gpio_get_input(pin) != 0; }
bool card_present(void) { return !board_level(PIN_TF_CD); }

extern void bk_delay_us(uint32_t us);
static bool same_socket(uint32_t epoch);
#include "tf_pads.inc"
#include "tf_wake.inc"
#include "tf_meter.inc"
#include "tf_power.inc"

void board_light_test(void)
{
    const unsigned leds[] = {PIN_LED_R, PIN_LED_G, PIN_LED_B};
    for (unsigned i = 0; i < 3; ++i) board_output(leds[i], true);
    for (unsigned i = 0; i < 3; ++i) {
        board_output(leds[i], false);
        rtos_delay_milliseconds(40);
        board_output(leds[i], true);
    }
}

void board_beep(void)
{
    /* PWM1, 26 MHz / 6500 = 4 kHz. The PCB NPN base idles low. */
    pwm_init_config_t cfg = {.period_cycle=6500, .duty_cycle=3250};
    if (bk_pwm_driver_init() == BK_OK && bk_pwm_init(PWM_ID_1, &cfg) == BK_OK) {
        gpio_dev_unmap(PIN_BUZZ_PWM);
        if (gpio_dev_map(PIN_BUZZ_PWM, GPIO_DEV_PWM1) == BK_OK && bk_pwm_start(PWM_ID_1) == BK_OK) {
            rtos_delay_milliseconds(45);
            bk_pwm_stop(PWM_ID_1);
        }
        bk_pwm_deinit(PWM_ID_1);
    }
    board_output(PIN_BUZZ_PWM, false);
}
