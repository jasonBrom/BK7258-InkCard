#define main display_suite
#include "test_display.c"
#include "home_return.h"
#include "ink_exposure.h"
#undef main
static void test_return(void)
{
    home_return_t h={0};
    for(unsigned i=0;i<=6000;i++){
        uint32_t done=UINT32_MAX-450;
        home_return_painted(&h,true,false,false,false,done-4000,0,0);
        home_return_painted(&h,true,true,false,true,done,done-i,17);
        if(i==6000){assert(!h.armed);continue;}
        assert(h.armed && h.serial==17 && h.delay>=1200 && h.delay<=2400);
        assert(home_return_wait(&h,done)==h.delay);
        assert(!home_return_due(&h,true,done+h.delay-1));
        assert(home_return_due(&h,true,done+h.delay));
        assert(!home_return_due(&h,true,done+h.delay+1));
        home_return_painted(&h,true,true,false,true,done,done-i,18);
        assert(!h.armed);
    }
    home_return_painted(&h,true,true,true,true,7000,5500,3);
    assert(h.armed && h.delay==1650);
    assert(!home_return_due(&h,false,7100) && !h.armed);
    home_return_painted(&h,true,true,true,true,7000,5500,3);
    assert(!home_return_due(&h,true,10500) && !h.armed);
    home_return_painted(&h,false,true,true,true,7100,5500,3);
    assert(!h.armed);
    home_return_painted(&h,true,true,true,true,10000,0,0);
    assert(h.armed && h.delay==1200);
    home_return_painted(&h,true,true,true,false,12000,10000,4);
    assert(!h.armed);
    puts("PASS 6001 sample ages, return once, full, reboot, cancel, failure, stale and rollover");
}
static void test_base_pass(void)
{
    const unsigned m=EPD_BURST|EPD_USB_CACHE|EPD_BASE_PASS;
    for(unsigned j=0;j<2;j++){
        swap=delayed=j!=0;
        epd_service(tick,true);
        simulate_busy=1499;
        memset(fb,0xff,sizeof fb);
        memset(fb+6700,0,12000);
        tick=UINT32_MAX-1730;
        unsigned n=activations,l=luts;
        assert(epd_present(fb,m|EPD_CLEAN) && mode==0xf7);
        assert(activations==n+1 && epd_base_wait(tick)==12);
        unsigned p=payload,old=sent_before,newer=sent_after;
        tick+=11;
        assert(!epd_base_poll(tick,true,NULL) && epd_base_wait(tick)==1);
        tick++;simulate_busy=820;
        assert(epd_base_poll(tick,true,NULL) && mode==0xff);
        assert(activations==n+2 && luts==l && payload==p);
        assert(sent_before==old && sent_after==newer && !armed && power);
        assert(!epd_base_poll(tick,true,NULL) && epd_air_wait(tick)==4500);
        compare();
        tick+=4500;fb[35]^=8;
        assert(epd_present(fb,m) && mode==0xcf && epd_base_wait(tick)==UINT32_MAX);
        assert(activations==n+3);
        compare();
        assert(epd_present(fb,m) && activations==n+3);
        assert(epd_present(fb,m|EPD_PHOTO_INDEX) && activations==n+3);
        assert(epd_base_wait(tick)==UINT32_MAX);
        assert(epd_present(fb,m) && mode==0xf7);
        assert(epd_base_wait(tick)==12 && !epd_base_poll(tick,false,NULL));
        tick+=60;assert(!epd_base_poll(tick,true,NULL));
        assert(epd_present(fb,m|EPD_CLEAN) && mode==0xf7);
        tick+=351;assert(!epd_base_poll(tick,true,NULL));
        assert(epd_present(fb,m|EPD_CLEAN) && mode==0xf7);
        epd_service(tick,true);
        assert(!epd_base_poll(tick+100,true,NULL) && !power);
        assert(epd_present(fb,EPD_CLEAN|EPD_BASE_PASS) && power);
        tick+=50;assert(epd_base_poll(tick,true,NULL) && !power);
        assert(epd_present(fb,m|EPD_CLEAN|EPD_RAPID) && mode==0xf7);
        assert(epd_base_wait(tick)==UINT32_MAX);
    }
    assert(epd_present(fb,m|EPD_CLEAN));
    tick+=12;skip_busy=true;simulate_busy=0;
    assert(epd_base_poll(tick,true,NULL) && !power);
    skip_busy=false;
    assert(epd_present(fb,m) && mode==0xf7 && epd_base_wait(tick)==UINT32_MAX);
    compare();epd_service(tick,true);
    puts("PASS base F7 to one stock FF, zero pixel writes, 2 RAM layouts, input, expiration, power, failure and fallback");
}
static void sensor_frames(void)
{
    const unsigned sensor=EPD_BURST|EPD_USB_CACHE|EPD_SENSOR;
    const unsigned patterns[]={1,9,1951,47999,0,38122,7,11215,13371,2819,480,482,31697};
    allow_narrow=true;
    simulate_busy=825;
    for(unsigned k=0;k<3;k++){
        swap=k==1;delayed=k==2;
        memset(fb,255,sizeof fb);
        assert(epd_present(fb,sensor|EPD_CLEAN));
        unsigned gates=narrow_triggers;
        for(unsigned i=0;i<sizeof patterns/sizeof *patterns;i++){
            if(k==2)swap=!swap;
            tick+=5000;
            unsigned n=activations;
            fb[patterns[i]]^=129;
            assert(epd_present(fb,sensor) && mode==0xff && activations==n+1);
            compare();
            assert(!memcmp(ram[0],glass,sizeof glass) && !memcmp(ram[1],glass,sizeof glass));
            assert(epd_present(fb,sensor) && activations==n+1);
        }
        assert(narrow_triggers-gates==sizeof patterns/sizeof *patterns);
        /* A lost mirror write must not lie about RAM or drive twice. */
        fail_after_activation=activations+1;
        fb[72]^=64;
        assert(epd_present(fb,sensor) && !power && activations==fail_after_activation);
        compare();fail_after_activation=0;
        fb[99]^=3;
        unsigned p=payload;
        assert(epd_present(fb,sensor) && mode==0xff && payload-p==2*BADGE_FB_SIZE);
        compare();
        /* Simulate a page jump with no local sync followed by a sensor
         * delta, interleaved power loss and a changed last column. */
        memset(fb,0,24000);assert(epd_present(fb,EPD_BURST));compare();
        fb[40000]^=2;assert(epd_present(fb,sensor));compare();
        epd_service(tick,true);
        fb[18000]^=8;assert(epd_present(fb,sensor));compare();
    }
    assert(epd_present(fb,EPD_CLEAN));unsigned start=tick;
    for(unsigned i=1;i<=8;i++){
        tick+=5000;
        for(unsigned y=16;y<32;y++)for(unsigned x=4;x<8;x++)fb[y*60+x]^=255;
        assert(epd_present(fb,sensor) && !epd_last_full());
        compare();assert(!epd_air_care(start+299999));
        assert(epd_air_care(start+300000)==(i==8));
    }
    assert(epd_present(fb,EPD_CLEAN) && !epd_air_care(tick+300000));
    allow_narrow=swap=delayed=false;
    puts("PASS SSD1677 bounded deltas, dual RAM writeback, alternated swap, write loss, 32x16 local exposure and five-minute floor");
}
static void test_tile_budget(void)
{
    ink_exposure_t e={0};
    static uint8_t a[BADGE_FB_SIZE+1],b[BADGE_FB_SIZE+1];
    unsigned last=0;
    for(unsigned count=0;count<=512;count++){
        unsigned cost=ink_tile_cost(count);
        assert(cost>=last && cost<=count);
        assert(cost==(count*count*count+512*512-1)/(512*512));
        last=cost;
    }
    assert(ink_tile_cost(0)==0 && ink_tile_cost(512)==512);
    ink_expose(&e,a+1,b+1);assert(e.peak==0);
    /* Unaligned buffers. Only the last tile in the last row changes.
     * 25% of its dots flip every time, then exactly half do. */
    for(unsigned y=BADGE_H-16;y<BADGE_H;y++)b[1+y*(BADGE_W/8)+BADGE_W/8-1]=255;
    for(unsigned i=1;i<=96;i++){
        if(i&1)ink_expose(&e,a+1,b+1);else ink_expose(&e,b+1,a+1);
        assert(e.peak==8*i && e.peak==e.tile[EX_ROWS-1][EX_COLS-1]);
    }
    for(unsigned i=0;i<EX_COLS*EX_ROWS-1;i++)assert(!e.tile[i/EX_COLS][i%EX_COLS]);
    memset(&e,0,sizeof e);
    for(unsigned y=BADGE_H-16;y<BADGE_H;y++)b[1+y*(BADGE_W/8)+BADGE_W/8-2]=255;
    for(unsigned i=1;i<=64;i++){
        ink_expose(&e,a+1,b+1);
        assert(e.peak==64*i && (e.peak>=EX_LIMIT)==(i==64));
    }
    ink_expose(&e,a+1,b+1);assert(e.peak==EX_LIMIT);
    puts("PASS weighted tile exposure, edge alignment, sparse digits and solid transitions");
}
int main(void){
    test_tile_budget();
    test_return();
    no_cache=false;
    tick=UINT32_MAX-4000u;
    simulate_busy=1499;
    check(0xf7);
    assert(epd_air_wait(tick)==6000);
    unsigned done_at=tick;
    assert(epd_air_wait(tick+313u)==5687);
    assert(epd_air_wait(tick+5999u)==1 && !epd_air_wait(tick+6000u));
    tick+=6000;
    const unsigned m=EPD_BURST|EPD_USB_CACHE;
    simulate_busy=820;
    fb[33]^=1;
    assert(epd_present(fb,m)); compare();
    unsigned last=tick;
    assert(epd_air_wait(tick)==4500 && epd_air_wait(tick+67u)==4433);
    tick+=500;
    assert(epd_present(fb,m) && epd_air_wait(tick)==4000);
    assert(!epd_air_care(tick+301000u));
    /* Synchronous input is permitted during the passive hold. */
    memset(fb,0xff,sizeof fb);
    simulate_busy=1358;
    assert(epd_present(fb,m) && tick-last<4500); compare();
    assert(!epd_air_care(done_at+299999u) && epd_air_care(done_at+300000u));
    tick=done_at+300100u;
    assert(epd_present(fb,EPD_CLEAN) && mode==0xf7);compare();
    assert(!epd_air_care(tick+600000u));
    for(int i=0;i<12;i++){
        tick+=6000;
        memset(fb,(i&1)?0xff:0,4096);
        assert(epd_present(fb,m));compare();
    }
    assert(!epd_air_care(tick));assert(epd_air_care(tick+300000u));
    assert(epd_present(fb,EPD_CLEAN));compare();
    for(unsigned i=1;i<=96;i++){
        tick+=6000;
        fb[5]^=128;
        assert(epd_present(fb,m) && mode!=0xf7);compare();
        unsigned n=activations;
        assert(epd_present(fb,m) && n==activations);
        assert(epd_air_care(tick+6000)==(i==96));
    }
    assert(epd_present(fb,EPD_CLEAN) && mode==0xf7);
    assert(!epd_air_care(tick+600000));
    assert(epd_last_full());
    tick+=1200;
    unsigned before=activations;
    assert(epd_present(fb,m|EPD_RETURN) && !epd_last_full() && activations==before);
    fb[2870]^=1;
    assert(epd_present(fb,m|EPD_RETURN) && !epd_last_full() && mode==0xff);
    compare();
    assert(epd_air_wait(tick)==4500 && activations==before+1);
    sensor_frames();
    test_base_pass();
    puts("PASS stock maintenance after 96 active updates; no duplicate charges; F7 clears accumulated exposure");
    puts("PASS EPD clock rollover, full 6000, partial 4500, immediate input, repeated, sparse and dense frames");
    return 0;
}
