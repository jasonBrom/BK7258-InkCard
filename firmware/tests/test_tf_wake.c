/* Replay pad edges on the cold path. No SDK and no device required. */
#include "board_io.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
enum { PM_DEV_ID_SDIO=22, PM_CPU_FRQ_480M=6, PM_CPU_FRQ_DEFAULT=7, BK_OK=0, TF_IN=1 };
static unsigned clocks,stage,latency,app_stage,app_delay,fall,delay,epoch;
static bool driving,clk,low,released,voted,deny;
static uint64_t reply,r1;
static unsigned offset,glitch,r1_delay;
enum { CMD0=256, CMD8=432, R7=480, CMD55=544, R1=592 };
static bool same_socket(uint32_t n){return n==epoch;}
static unsigned stuck,falling,observed,bad_power;
static bool tf_enable_high(void){return !bad_power || clocks<bad_power;}
static void trace(const char *fmt,...)
{
    va_list ap;va_start(ap,fmt);
    if(strstr(fmt,"TFWIRE")){
        stage=va_arg(ap,unsigned);latency=va_arg(ap,unsigned);
    }else if(strstr(fmt,"TFR1")){
        app_stage=va_arg(ap,unsigned);app_delay=va_arg(ap,unsigned);
    }else{
        unsigned l=va_arg(ap,unsigned),h=va_arg(ap,unsigned);
        unsigned q=va_arg(ap,unsigned),us=va_arg(ap,unsigned);
        assert(l==(stuck==2?0u:256u) && h==(stuck==1?0u:256u));
        assert(q==(stuck==3?0u:256u) && us==1536);
        observed=va_arg(ap,unsigned);
    }
    va_end(ap);
}
#define BK_LOGI(t,...) trace(__VA_ARGS__)
static int bk_pm_module_vote_cpu_freq(int id,int rate)
{
    assert(id==PM_DEV_ID_SDIO);
    if(rate==PM_CPU_FRQ_480M){assert(!voted);if(deny)return -1;voted=true;}
    else{assert(voted && rate==PM_CPU_FRQ_DEFAULT);voted=false;}
    return BK_OK;
}
static uint64_t bk_aon_rtc_get_us(void){return (uint32_t)(UINT32_MAX-189u+clocks*6u);}
static void bk_gpio_enable_input(unsigned pin){assert(pin==PIN_SD_CLK && !clk);}
static void bk_delay_us(unsigned us){assert(us==(clk?1u:2u));delay++;}
void board_input(unsigned pin){assert(pin==PIN_SD_CLK && !driving && !clk);released=true;}
static void bk_gpio_disable_output(unsigned p){assert(p==PIN_SD_CMD && !clk);driving=false;}
static void bk_gpio_enable_output(unsigned p){assert(p==PIN_SD_CMD && !clk && low);driving=true;}
static void bk_gpio_set_output_low(unsigned p)
{
    if(p==PIN_SD_CMD){assert(!driving);low=true;return;}
    assert(p==PIN_SD_CLK && clk);clk=false;
    clocks++;if(clocks==fall)epoch++;
}
static void frame(uint64_t bits,unsigned start){assert(driving!=((bits>>(47u-(clocks-start)))&1u));}
static void bk_gpio_set_output_high(unsigned p)
{
    assert(p==PIN_SD_CLK && !clk && !released && (voted || deny));
    clk=true;
    if(clocks>=CMD0 && clocks<CMD0+48 && !stuck && fall!=48)frame(0x400000000095ULL,CMD0);
    else if(clocks>=CMD8 && clocks<R7 && !glitch && !fall && !bad_power)frame(0x48000001aa87ULL,CMD8);
    else if(clocks>=CMD55 && clocks<R1 && offset>=64 && !fall && !bad_power)frame(0x770000000065ULL,CMD55);
    else if(!glitch && !fall && !bad_power)assert(!driving);
}
bool board_level(unsigned p)
{
    if(p==PIN_SD_CLK)return stuck==2 || (stuck!=1 && clk);
    if(p==PIN_SD_D0)return !(stuck==3 || (falling && clocks>=310 && clocks<328));
    assert(p==PIN_SD_CMD && !released);
    if(!clk)return true;
    if(glitch && clocks==glitch)return driving;
    if(offset<64 && clocks>=R7+offset && clocks<R7+offset+48)
        return (reply>>(R7+offset+47-clocks))&1u;
    if(r1_delay<64 && clocks>=R1+r1_delay && clocks<R1+r1_delay+48)
        return (r1>>(R1+r1_delay+47-clocks))&1u;
    return !driving;
}
static unsigned bk_gpio_get_value(unsigned p){return board_level(p);}
#include "tf_wake.inc"
static void run(unsigned expected,unsigned a)
{
    clocks=stage=latency=epoch=delay=app_stage=app_delay=0;
    released=low=false;tf_wake(0);
    assert(stage==expected && app_stage==a && released && !voted && !driving && delay==clocks*2);
    if(expected==5)assert(latency==offset && clocks==R7+offset+48+10);
    if(expected==3)assert(latency==64);
    if(a==2)assert(app_delay==64 && clocks==R1+64+10);
    if(a==4)assert(app_delay==r1_delay && clocks==R1+r1_delay+48+10);
}
int main(void)
{
    reply=0x08000001aa13ULL;
    r1=0x370000002095ULL;
    for(offset=0;offset<64;offset++)run(5,0);
    for(r1_delay=0;r1_delay<64;r1_delay++)run(3,4);
    run(3,2);
    deny=true;run(3,2);deny=false;
    r1_delay=5;r1^=2;run(3,3);
    r1=0x370000012083ULL;run(3,4);
    r1=0x370000000001ULL;run(3,3);
    glitch=CMD55+5;run(3,1);glitch=0;
    fall=CMD55-1;run(3,0);fall=0;
    offset=4;reply^=1;run(4,0);
    glitch=CMD0+8;run(1,0);glitch=CMD8+8;run(2,0);glitch=0;
    fall=48;run(0,0);fall=CMD0+3;run(1,0);fall=0;
    bad_power=200;run(0,0);bad_power=410;run(1,0);bad_power=0;
    for(stuck=1;stuck<=3;stuck++)run(0,0);
    stuck=0;falling=1;run(4,0);assert(observed==18);
    puts("PASS TF 256 clocks, native CMD0/8/55, 128 R7/R1 offsets, invalid frames, supply, pad and removal faults");
    return 0;
}
