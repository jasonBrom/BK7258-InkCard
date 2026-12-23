#include "board_io.h"
#include <assert.h>
#include <stdio.h>
#define BK_LOGI(...) ((void)0)
static bool usb,inserted,powered;
static unsigned lines,inputs,epoch,starts,ends;
static uint32_t now;
static uint32_t rtos_get_time(void){return now;}
static void rtos_delay_milliseconds(unsigned ms){assert(ms==80);now+=ms;}
bool card_present(void){return inserted;}
uint32_t card_change_count(void){return epoch;}
void board_input(unsigned pin){assert(!powered && pin>=PIN_SD_CLK && pin<=PIN_SD_D0);inputs|=1u<<(pin-PIN_SD_CLK);}
void board_output(unsigned pin,bool high)
{
    assert(pin==PIN_TF_EN && powered!=high && inputs==7);
    powered=high;if(high)starts++;else{ends++;inputs=0;}
}
bool board_level(unsigned pin)
{
    if(pin==PIN_USB_PRESENT_N)return !usb;
    assert(powered && (pin==PIN_SD_CMD || pin==PIN_SD_D0 || pin==PIN_TF_EN));
    return (lines&(pin==PIN_SD_CMD?1u:pin==PIN_SD_D0?2u:4u))!=0;
}
static unsigned faulty;
static unsigned bk_gpio_get_value(unsigned pin)
{
    if(faulty==pin)return 0xffffffffu;
    if(pin==PIN_SD_CLK)return 0x48u;
    return (pin==PIN_TF_EN?6u:12u)|(unsigned)board_level(pin);
}
#include "tf_pads.inc"
static void bk_gpio_enable_input(unsigned pin){assert(pin==PIN_TF_EN && powered);}
#include "tf_meter.inc"
int main(void)
{
    assert(!card_meter_start() && !starts);
    usb=true;
    for(lines=0;lines<7;lines++)assert(!card_meter_start() && !powered);
    assert(card_meter_start());assert(tf_mux_mask()==1);
    faulty=PIN_TF_EN;assert(!card_meter_poll(true) && !powered);
    faulty=PIN_SD_D0;assert(!card_meter_start() && !powered);
    faulty=PIN_SD_CMD;assert(!card_meter_start() && !powered);
    faulty=0;
    now=UINT32_MAX-250;
    assert(card_meter_start() && powered && card_meter_active());
    assert(!card_meter_start() && card_meter_poll(true)==59920);
    now+=59919;assert(card_meter_poll(true)==1);now++;
    assert(!card_meter_poll(true) && !powered);
    assert(card_meter_start());inserted=true;assert(!card_meter_poll(true));
    assert(card_meter_start());epoch++;assert(!card_meter_poll(true));
    assert(card_meter_start());usb=false;assert(!card_meter_poll(true));usb=true;
    assert(card_meter_start());assert(!card_meter_poll(false));
    assert(card_meter_start());lines=4;assert(!card_meter_poll(true));lines=7;
    assert(card_meter_start());card_meter_stop();card_meter_stop();
    assert(starts==ends && !powered);
    puts("PASS TF meter 60s cutoff including wrap, 7 line errors, cancellation, lost USB and contact edges");
    return 0;
}
