/* Replay the pad edges used on timeout, independent of the SDK driver. */
#include "board_io.h"
#include <assert.h>
#include <stdio.h>
static unsigned clocks,stage,latency,fall,delay,epoch;
static bool driving,clk,low,released;
static uint64_t reply;
static unsigned offset,glitch;
static const unsigned bits=48;
static const uint64_t idle_frame=0x400000000095ULL,cond_frame=0x48000001aa87ULL;
static bool same_socket(uint32_t n){return n==epoch;}
static unsigned stuck,falling,observed;
static void board_trace(unsigned s,unsigned w){stage=s;latency=w;}
static void pad_trace(unsigned l,unsigned h,unsigned q,unsigned us,unsigned d)
{
    assert(l==(stuck==2?0u:96u) && h==(stuck==1?0u:96u));
    assert(q==(stuck==3?0u:96u) && us==960);
    observed=d;
}
#define BK_LOGI(t,f,...) _Generic((char (*)[sizeof f])0, char (*)[sizeof "TFWIRE=%u,%u\r\n"]:board_trace, default:pad_trace)(__VA_ARGS__)
static uint64_t bk_aon_rtc_get_us(void){return (uint32_t)(UINT32_MAX-189u+clocks*10u);}
static void bk_gpio_enable_input(unsigned pin){assert(pin==PIN_SD_CLK && !clk);}
static void rtos_delay_milliseconds(unsigned ms){assert(ms==50);}
static void bk_delay_us(unsigned us)
{
    assert(us==(clocks<96?(clk?2u:3u):(clk?3u:4u)));delay++;
}
void board_output(unsigned pin,bool high)
{
    assert(pin==PIN_SD_CLK && !high && !driving && !clk);
    released=false;
}
void board_input(unsigned pin)
{
    assert(pin==PIN_SD_CLK && !driving && !clk);released=true;
}
static void bk_gpio_disable_output(unsigned p){assert(p==PIN_SD_CMD && !clk);driving=false;}
static void bk_gpio_enable_output(unsigned p){assert(p==PIN_SD_CMD && !clk && low);driving=true;}
static void bk_gpio_set_output_low(unsigned p)
{
    assert(p==PIN_SD_CMD && !driving);
    low=true;
}
static void bk_gpio_set_output_value(unsigned p,bool v)
{
    /* The BK7258 setter enables the pad. It must only be used on CLK. */
    assert(p==PIN_SD_CLK && v!=clk && !released);
    clk=v;
    if(!v){clocks++;if(clocks==fall)epoch++;return;}
    if(clocks>=96 && clocks<144 && fall!=48 && !stuck)
        assert(driving!=((idle_frame>>(143-clocks))&1u));
    else if(clocks>=208 && clocks<256 && !glitch && !fall)
        assert(driving!=((cond_frame>>(255-clocks))&1u));
    else if(clocks<96 || (clocks>=144 && clocks<208) || clocks>=256)assert(!driving);
}
bool board_level(unsigned p)
{
    if(p==PIN_SD_CLK)return stuck==2 || (stuck!=1 && clk);
    if(p==PIN_SD_D0)return !(stuck==3 || (falling && clocks>=145 && clocks<163));
    assert(p==PIN_SD_CMD && !released);
    if(!clk)return true;
    if(glitch && clocks==glitch)return driving;
    if(clocks>=256+offset && clocks<256+offset+bits)
        return (reply>>(255+offset+bits-clocks))&1u;
    return !driving;
}
#include "tf_wake.inc"
static void run(unsigned expected)
{
    clocks=stage=latency=epoch=delay=0;low=false;tf_wake(0);
    assert(stage==expected && released && !driving && delay==clocks*2);
    if(expected==5)assert(latency==offset && clocks==256+offset+bits+10);
    if(expected==3)assert(latency==64 && clocks==330);
}
int main(void)
{
    reply=0x08000001aa13ULL;
    for(offset=0;offset<64;offset++)run(5);
    run(3);
    offset=4;reply^=1;run(4);
    glitch=112;run(1);glitch=224;run(2);glitch=0;
    fall=48;run(0);fall=108;run(1);
    fall=0;
    for(stuck=1;stuck<=3;stuck++)run(0);
    stuck=0;falling=1;run(4);assert(observed==18);
    puts("PASS TF 96 clocks, CMD0/CMD8 edges, 64 R7 delays, stuck pads, removal and timeout");
    return 0;
}
