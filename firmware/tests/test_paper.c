/* Exercise the real display task with the same SPI oracle as test_display.
 * Time passes by advancing the mock clock, not by sleeping or driving glass. */
#define main ordinary_display_tests
#define bk_spi_write_bytes_async bus_write
#define board_level bus_level
#include "test_display.c"
#undef board_level
#undef bk_spi_write_bytes_async
#undef main

static bool dry_run,usb=true;
static unsigned operations,fail_at,steps,disconnect_after;
bool board_level(unsigned pin)
{
    if(pin==PIN_USB_PRESENT_N)return !usb || (disconnect_after && steps>=disconnect_after);
    return bus_level(pin);
}
int bk_spi_write_bytes_async(spi_id_t id,const void *v,uint32_t n)
{
    const uint8_t *data=v;
    if(dry_run){
        if(++operations==fail_at)return -1;
        if(!dc && data[0]==0x20){
            assert(mode==0xf7 && steps<7 && !x0 && !y0 && x1==799 && y1==479);
            assert(ram_x==0 && ram_y==0 && ready_axes==3);
            if(steps<6){
                for(unsigned j=0;j<sizeof ram;j++)
                    assert(((uint8_t *)ram)[j]==((steps&1)?255:0));
            }
            steps++;
        }
    }
    return bus_write(id,v,n);
}
#include "display.c"

#include "panel_cycle.h"
static unsigned first_cost;
static bool scrub(unsigned stop)
{
    unsigned before=activations;
    static uint8_t target[sizeof fb];
    memcpy(target,fb,sizeof fb);
    operations=steps=0;fail_at=stop;dry_run=true;
    bool ok=true;
    paper_cycle_t run={0};
    paper_begin(&run,usb);
    for(unsigned n=0;n<6;n++){
        paper_step_t current=paper_step(&run,tick,true,!board_level(PIN_USB_PRESENT_N));
        if(current==PAPER_ABORT){ok=false;break;}
        assert(current==PAPER_DRAW && paper_color(&run)==((n&1)?255:0));
        memset(fb,paper_color(&run),sizeof fb);
        if(!epd_present_poll(fb,EPD_CLEAN,poll_watch)){ok=false;break;}
        if(!n && !stop)first_cost=operations;
        assert(epd_last_full() && !epd_last_rapid());
        compare();
        paper_ended(&run,tick);
        /* Hold each new image starting after BUSY, including final white. */
        assert(paper_wait(&run,tick)==3000u);
        tick+=2999;
        assert(paper_step(&run,tick,true,usb)==PAPER_WAIT && paper_wait(&run,tick)==1);
        tick++;
    }
    memcpy(fb,target,sizeof fb);
    if(ok){
        assert(paper_step(&run,tick,true,usb)==PAPER_DONE && !run.active);
        assert(paper_step(&run,tick,true,usb)==PAPER_OFF);
        ok=epd_present_poll(fb,EPD_CLEAN,poll_watch);
    }
    dry_run=false;
    assert(!wait_hook && !repair.armed && !power && !active && !base_pending);
    assert(!busy_bytes && !wrong_origin && !no_arm && activations==before+steps);
    if(ok){
        assert(steps==7 && epd_last_full() && !epd_last_rapid());
        compare();
    }
    return ok;
}
static void clean_tests(void)
{
    no_cache=false;simulate_busy=33;
    for(unsigned i=0;i<sizeof fb;i++)fb[i]=(uint8_t)(i*39u+i/71u);
    paper_cycle_t c={0};
    assert(paper_step(&c,tick,true,true)==PAPER_OFF);
    for(unsigned i=0;i<6;i++){
        paper_begin(&c,true);
        c.shown=i;paper_ended(&c,UINT32_MAX-1980u);
        assert(paper_step(&c,1018u,true,true)==PAPER_WAIT);
        c.cancel=true;
        assert(paper_step(&c,1019u,true,true)==PAPER_ABORT && !c.active);
        paper_begin(&c,false);assert(paper_step(&c,0,false,false)==PAPER_ABORT);
    }
    for(unsigned n=0;n<4;n++){
        usb=!!(n&1);swap=delayed=!!(n&2);
        assert(scrub(0));
        unsigned prev=activations;
        assert(epd_present(fb,EPD_USER_FULL) && activations==prev);
        fb[310]^=0x04;assert(epd_present(fb,EPD_USER_FULL) && epd_last_full());
        assert(activations==prev+1);compare();
        fb[313]^=0x04;check(0xff);
    }
    usb=true;swap=delayed=false;
    assert(scrub(0));
    unsigned count=first_cost-2;
    for(unsigned j=1;j<=count;j++){
        assert(!scrub(j) && operations==j);
        if(j==1 || j%29==0 || j==count)check(0xf7);
    }
    skip_busy=true;simulate_busy=0;
    assert(!scrub(0) && steps==1);
    skip_busy=false;simulate_busy=31;check(0xf7);
    disconnect_after=1;
    assert(!scrub(0) && steps==1);
    disconnect_after=0;
    no_cache=true;shown=NULL;synced=false;
    assert(scrub(0) && !synced);
    no_cache=false;check(0xf7);
    printf("PASS three factory black/white pairs, 6 holds x 3000 ms, restore, %u SPI faults, USB loss, no cache and full-on-change\n",count);
}

static void expectation(bool full,unsigned extra)
{
    unsigned before=activations;
    assert(epd_present(fb,EPD_DWELL|extra) && epd_last_full()==full);
    assert(activations==before+1 && mode==(full?0xf7:0xff));
    compare();
}
static void block(unsigned x,unsigned y,unsigned value)
{
    for(unsigned row=y;row<y+16;row++)memset(fb+60*row+x/8,(int)value,4);
}
static void age_tests(void)
{
    const uint32_t limit=1800u*1000u;
    /* Arbitrary clock phase, including a wrap while the device is static. */
    tick=UINT32_MAX-40000;
    memset(fb,255,sizeof fb);
    block(0,0,0);block(448,784,0);block(224,400,0);
    assert(scrub(0));
    tick=dwell.clock+limit-1;
    block(0,0,255);expectation(false,0);
    /* The same freshly changed tile is not old on the next clock tick. */
    block(0,0,0);expectation(false,0);
    unsigned before=activations;
    assert(epd_present(fb,EPD_DWELL) && before==activations);
    /* Single points, including those in old tiles, are not a page turn. */
    fb[244]^=4;expectation(false,0);
    /* A normal same-content F7 does not move the age of distant text. */
    assert(epd_present(fb,EPD_CLEAN) && epd_last_full());
    block(448,784,255);expectation(true,0);
    /* Only one correction until the changed content ages again. */
    block(224,400,255);expectation(false,0);
    /* A half-day face with a moving field. The changing field does not
     * reset the opposite corner. No visible command on a duplicate. */
    for(unsigned j=0;j<72;j++){
        tick+=10u*60u*1000u;
        fb[1200]^=8;
        expectation(false,0);
    }
    before=activations;
    assert(epd_present(fb,EPD_DWELL) && before==activations);
    block(0,0,255);expectation(true,EPD_PROSE);
    /* Filling long-white paper can reveal old glyphs in a dark banner. */
    tick+=limit;
    for(unsigned x=0;x<96;x+=32)block(x,64,0);
    expectation(true,0);
    /* Preserve the no-full-flash album entrance and an unflagged caller. */
    tick+=limit;
    block(0,64,255);expectation(false,EPD_PHOTO_INDEX);
    fb[42]^=8;expectation(true,0);
    tick+=limit;
    block(32,64,255);check(0xff);
    tick+=limit;
    block(64,64,255);
    ink_dwell_t saved=dwell;
    skip_busy=true;simulate_busy=0;
    assert(!epd_present(fb,EPD_DWELL) && !synced && !memcmp(&saved,&dwell,sizeof saved));
    skip_busy=false;simulate_busy=25;check(0xf7);
    /* Saturation, an untouched day, plus two absolute tick rollovers. */
    ink_record(&saved,123,NULL);
    ink_check_t delta={0};
    for(unsigned k=0;k<4;k++){
        ink_record(&saved,saved.clock+3000000000u,&delta);
        assert(saved.age[0][0]==UINT16_MAX);
    }
    assert(!busy_bytes && !wrong_origin && !no_arm);
    puts("PASS stationary content 1799s, 30min, 12h with 72 moving updates, two wraps, failure, no-op and gallery");
}

static void read_frame(const char *frame)
{
    FILE *f=fopen(frame,"rb");
    assert(f && fread(fb,1,sizeof fb,f)==sizeof fb && fgetc(f)==EOF);
    fclose(f);
}

/* Start with a known binary screen, optionally change a small field and
 * perform occasional normal refreshes. Only accumulated stationary content
 * may upgrade a page turn. Check the whole panel, not only the command. */
static void turn(const char *target,unsigned seconds,unsigned moves,unsigned flags,bool full)
{
    synced=false;
    read_frame("air_ready.raw");
    assert(epd_present(fb,EPD_CLEAN|EPD_SENSOR) && synced && epd_last_full());
    compare();
    uint32_t start=tick;
    for(unsigned j=1;j<=moves;j++){
        tick=start+(uint32_t)((uint64_t)seconds*1000*j/(moves+1));
        fb[328*60+4]^=3;
        assert(epd_present(fb,EPD_SENSOR|EPD_DWELL|(j%10?0:EPD_CLEAN)));
        compare();
    }
    tick=start+seconds*1000;
    unsigned n=activations;
    assert(epd_present(fb,EPD_DWELL|EPD_SENSOR) && n==activations);
    read_frame(target);
    assert(epd_present(fb,EPD_DWELL|flags));
    assert(epd_last_full()==full && mode==(full?0xf7:0xff));
    assert(activations==n+1 && !busy_bytes && !wrong_origin && !no_arm);
    compare();
    assert(epd_present(fb,EPD_DWELL|flags) && activations==n+1);
}
/* Independent coordinate oracle including byte carries, the last two
 * legal rows/columns, all 25 from/to pairs and a wrap in the clock. */
static uint8_t centred[BADGE_FB_SIZE];
static void coordinates(unsigned place)
{
    static const int xoff[]={0,-1,2,1,-2},yoff[]={0,2,1,-2,-1};
    assert(place<5);
    for(int y=0;y<800;y++)for(int x=0;x<480;x++){
        int sx=x-xoff[place],sy=y-yoff[place];
        int bit=(unsigned)sx>=480 || (unsigned)sy>=800 ||
            (centred[sy*60+sx/8]&(128u>>(sx%8)));
        assert(!!(fb[y*60+x/8]&(128u>>(x%8)))==bit);
    }
}
static void position_tests(void)
{
    memset(centred,255,sizeof centred);
    for(int y=2;y<798;y++)for(int x=2;x<478;x++)
        if(x==2 || x==477 || y==2 || y==797 || (x*349+y*103+x*y)%13<3)
            centred[y*60+x/8]&=~(128u>>(x%8));
    assert(ink_inset(centred));
    for(unsigned from=0;from<5;from++)for(unsigned to=0;to<5;to++){
        memcpy(fb,centred,sizeof fb);
        ink_place(fb,0,from);coordinates(from);
        ink_place(fb,from,to);coordinates(to);
        ink_place(fb,to,0);assert(!memcmp(fb,centred,sizeof fb));
    }
    for(unsigned i=0;i<4;i++){
        unsigned x=i<2?i?478:1:204,y=i<2?551:i==2?1:798;
        memcpy(fb,centred,sizeof fb);
        fb[y*60+x/8]&=~(128u>>(x%8));
        assert(!ink_inset(fb));
    }
    puts("PASS all 25 home offset transitions against 384000 dots, four edges, no round-trip loss");
}
static void move_tests(void)
{
    const unsigned sensor=EPD_SENSOR|EPD_DWELL,auto_air=sensor|EPD_PASSIVE;
    const unsigned period=1800000u;
    unsigned first=0,fixed=0;
    for(unsigned pack=0;pack<4;pack++){
        swap=!!(pack&1);delayed=!!(pack&2);
        tick=UINT32_MAX-350000u;
        read_frame("02photo.raw");
        assert(epd_present(fb,EPD_PHOTO_INDEX|EPD_CLEAN) && !home.active);
        read_frame("desk_138.raw");assert(ink_inset(fb));
        memcpy(centred,fb,sizeof fb);
        assert(epd_present_poll(fb,sensor,NULL) && home.active && !home.place);
        uint8_t all[sizeof fb];memcpy(all,fb,sizeof fb);
        compare();
        uint32_t initial=home.since;
        tick=initial+period-1;
        assert(epd_present_poll(fb,auto_air|EPD_CLEAN,NULL) && !home.place);
        assert(epd_last_full() && home.since==initial);
        unsigned n=activations;
        tick+=period;
        assert(epd_present_poll(fb,auto_air,NULL) && n==activations && !home.place);
        /* A manual full or ineligible low-power slot cannot advance. */
        assert(epd_present_poll(fb,sensor|EPD_CLEAN,NULL) && !home.place);
        assert(epd_present_poll(fb,(auto_air&~EPD_DWELL)|EPD_CLEAN,NULL) && !home.place);
        assert(home.since==initial);
        for(unsigned j=1;j<=5;j++){
            memcpy(fb,centred,sizeof fb);
            tick+=period;
            n=activations;
            assert(epd_present_poll(fb,auto_air|EPD_CLEAN,NULL));
            assert(epd_last_full() && activations==n+1 && mode==0xf7 && home.place==j%5);
            coordinates(j%5);compare();
            for(unsigned b=0;b<sizeof fb;b++)all[b]|=fb[b];
            /* Identical target arrives unshifted on every callback. */
            memcpy(fb,centred,sizeof fb);
            assert(epd_present_poll(fb,auto_air,NULL) && activations==n+1);
            coordinates(j%5);
            memcpy(fb,centred,sizeof fb);
            fb[328*60+4]^=4;
            assert(epd_present_poll(fb,auto_air,NULL) && activations==n+2 && mode==0xff);
            compare();
        }
        if(!pack){
            for(unsigned b=0;b<sizeof fb;b++){
                first+=ink_count(centred[b]^255u);
                fixed+=ink_count(all[b]^255u);
            }
            assert(first && fixed<first/4);
        }
        /* A failed F7 did not move the logical position. On recovery
         * a lost history must not try a second offset. */
        tick+=period;
        memcpy(fb,centred,sizeof fb);
        ink_home_t before=home;
        skip_busy=true;simulate_busy=0;
        assert(!epd_present_poll(fb,auto_air|EPD_CLEAN,NULL) && !synced && !home_canvas && !wait_hook);
        assert(home.place==before.place && home.since==before.since);
        skip_busy=false;simulate_busy=32;
        memcpy(fb,centred,sizeof fb);
        assert(epd_present_poll(fb,auto_air,NULL) && epd_last_full() && !home.place);
        compare();
        tick+=period;
        assert(epd_present_poll(fb,auto_air|EPD_CLEAN,NULL) && home.place==1);
        read_frame("02photo.raw");memcpy(centred,fb,sizeof fb);
        assert(epd_present_poll(fb,EPD_PHOTO_INDEX,NULL) && !home.active && !epd_last_full());
        assert(!memcmp(fb,centred,sizeof fb));compare();
    }
    printf("PASS rendered home at 5 positions, black in all %u/%u, four RAM histories, failed BUSY and photo exit\n",fixed,first);
}
static void rendered_tests(void)
{
    simulate_busy=32;no_cache=false;usb=true;allow_narrow=true;
    move_tests();
    const char *targets[]={"air_iaq_trend.raw","purge_options.raw","02photo.raw"};
    for(unsigned pack=0;pack<4;pack++){
        swap=!!(pack&1);delayed=!!(pack&2);
        for(unsigned j=0;j<3;j++){
            unsigned flags=j==2?EPD_PHOTO_INDEX:0;
            turn(targets[j],15,0,flags,false);
            turn(targets[j],1799,0,flags,false);
            turn(targets[j],1800,0,flags,j!=2);
            turn(targets[j],43200,72,flags,j!=2);
        }
    }
    puts("PASS 48 rendered dwell cases, unchanged gallery entry and no duplicate activation");
}
int main(int argc,char **argv)
{
    if(argc==2){
        assert(!strcmp(argv[1],"--rendered"));
        rendered_tests();
        return 0;
    }
    assert(argc==1);
    clean_tests();
    age_tests();
    position_tests();
    return 0;
}
