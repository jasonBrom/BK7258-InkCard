/* Fault injection for the real P8 rail sequence. Never touches a device. */
#include "board_io.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum {GPIO_SDIO_MAP_MODE1=1,BK_OK=0,BK_ERR_SDIO_HOST_CMD_RSP_TIMEOUT=-0x3902};
#define BK_LOGI(...) ((void)0)
#define BK_LOGW(...) ((void)0)
enum edge { NONE, INITIAL, PROBING, BETWEEN, SECOND, REMOVED, REPLACED, LAST };
static enum edge edge;
static uint32_t epoch,now,enabled_at,disabled_at;
static bool inserted,powered,mapped,driver,fail_pin,bad_enable,bad_mux,clock_low;
static unsigned probes,starts,stops,floating,off_reads,on_reads;
static unsigned off_bus,on_bus;
static int response[2];

bool card_present(void){return inserted;}
bool board_level(unsigned pin)
{
    assert(!driver && !mapped && (pin==PIN_SD_CMD || pin==PIN_SD_D0));
    if(powered){
        assert(starts==2 && now-enabled_at>=240u && off_reads==2);
        on_reads++;
    }else{
        assert(starts==1 && floating==7u && now-disabled_at>=650u);
        off_reads++;
    }
    return ((powered?on_bus:off_bus)&(pin==PIN_SD_CMD?1u:2u))!=0;
}
uint32_t card_change_count(void){return epoch;}
static void rtos_delay_milliseconds(unsigned delay)
{
    now+=delay;
    if((edge==INITIAL && starts==1 && powered) || (edge==BETWEEN && !powered) ||
       (edge==SECOND && starts==2 && powered))epoch+=2;
}
void board_output(unsigned pin,bool high)
{
    assert(pin==PIN_TF_EN && powered!=high);
    powered=high;
    if(high){
        assert(!driver && !mapped);
        if(starts)assert(now-disabled_at>=650);
        enabled_at=now;starts++;floating=0;
    }else{
        assert(!driver && floating==7u);
        disabled_at=now;stops++;
    }
}
void board_input(unsigned pin)
{
    assert(!driver && (!mapped || powered));
    assert(pin==PIN_SD_CMD || pin==PIN_SD_CLK || pin==PIN_SD_D0);
    floating|=1u<<(pin-PIN_SD_CLK);
}
static void bk_gpio_set_output_low(unsigned pin){assert(!powered && pin==PIN_SD_CLK);clock_low=true;}
static void bk_gpio_enable_output(unsigned pin){assert(!powered && pin==PIN_SD_CLK && clock_low);}
static void bk_gpio_enable_input(unsigned pin){assert(powered && pin==PIN_TF_EN);}
static unsigned bk_gpio_get_value(unsigned pin)
{
    if(pin==PIN_TF_EN)return powered && !bad_enable?7u:0u;
    if(mapped)return (bad_mux && pin==PIN_SD_D0)?12u:0x48u;
    return 12u|(unsigned)board_level(pin);
}
#include "tf_pads.inc"
static int gpio_sdio_one_line_sel(unsigned mode)
{
    assert(powered && !mapped && clock_low && mode==GPIO_SDIO_MAP_MODE1);clock_low=false;
    assert(now-enabled_at>=(starts==1?20u:240u));
    mapped=!fail_pin;return fail_pin?-1:BK_OK;
}
static int bk_sd_card_init(void)
{
    assert(probes<2 && powered && mapped && !driver);
    int rc=response[probes++];
    if(edge==PROBING && probes==1)epoch+=2;
    if(edge==REPLACED && probes==2)epoch+=2;
    if(edge==REMOVED){epoch++;inserted=false;}
    driver=rc==BK_OK;
    return rc;
}
static int bk_sd_card_rw_sync(void){assert(driver);return BK_OK;}
static void bk_sd_card_deinit(void){driver=mapped=false;}
static unsigned wakes,pulls,drives;
static void tf_wake(uint32_t current)
{
    assert(!driver && !mapped && powered && current==epoch && starts==2 && on_bus==3);
    wakes++;
}
static void bk_gpio_pull_up(unsigned pin)
{
    if(!mapped){
        assert(on_bus==3 && starts==2 && powered && (pin==PIN_SD_CMD || pin==PIN_SD_D0));
        return;
    }
    assert(mapped && powered && starts==2 && pin==PIN_SD_CMD+pulls);pulls++;
}
static void bk_gpio_set_capacity(unsigned pin,unsigned drive)
{
    assert(mapped && powered && starts==2 && pin==PIN_SD_CLK+drives && drive==3);drives++;
}
bool card_meter_active(void){return false;}
void card_meter_stop(void){assert(0);}
#include "tf_power.inc"

static void run(enum edge e,int first,int second,unsigned count,bool success,bool timeout)
{
    edge=e;response[0]=first;response[1]=second;now=UINT32_MAX-50u;
    wakes=pulls=drives=probes=starts=stops=off_reads=on_reads=0;
    assert(card_start()==success);
    assert(wakes==(count==2 && on_bus==3));
    assert(pulls==(count==2?2u:0u) && drives==(count==2?3u:0u));
    assert(card_no_reply()==timeout && probes==count);
    assert(driver==success && powered==success);
    assert(off_reads==(starts==2?2u:0u) && on_reads==(count==2?2u:0u));
    if(success){assert(card_sync());card_stop();}
    assert(starts==stops && !driver && !mapped && !powered);
    inserted=true;
}
int main(void)
{
    const int miss=BK_ERR_SDIO_HOST_CMD_RSP_TIMEOUT;
    run(NONE,0,0,0,false,false); /* missing card */
    run(NONE,0,0,1,true,false);
    run(NONE,miss,0,2,true,false);
    run(NONE,miss,miss,2,false,true);
    run(NONE,0,0,1,true,false); /* no stale timeout */
    run(NONE,miss,-3,2,false,false);
    run(NONE,-3,0,1,false,false);
    bad_enable=true;run(NONE,0,0,0,false,false);bad_enable=false;
    bad_mux=true;run(NONE,0,0,0,false,false);bad_mux=false;
    fail_pin=true;run(NONE,0,0,0,false,false);fail_pin=false;
    run(INITIAL,0,0,0,false,false);
    run(PROBING,0,0,1,false,false);
    run(PROBING,miss,0,1,false,false);
    run(REMOVED,miss,0,1,false,false);
    run(BETWEEN,miss,0,1,false,false);
    run(SECOND,miss,0,1,false,false);
    run(REPLACED,miss,0,2,false,false);
    run(REPLACED,miss,miss,2,false,false);
    /* Never grant or refuse a mount on a line level alone. */
    for(off_bus=0;off_bus<4;off_bus++)for(on_bus=0;on_bus<4;on_bus++){
        run(NONE,miss,miss,2,false,true);
        run(NONE,miss,0,2,true,false);
    }
    puts("PASS TF preflight, one cold retry before mount, 18 power/error/removal paths, 32 line states");
    return 0;
}
