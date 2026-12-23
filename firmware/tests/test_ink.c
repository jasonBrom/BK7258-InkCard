/* Physical ghost intensity is a separate test. This test checks only
 * measured transitions, actual LUT bytes, BUSY and both RAM planes. */
#define main old_sanity
#include "test_display.c"
#undef main
#include "ink_change.h"
#include "ui_fixtures.h"
static model_t app;
#define air_usb_demo(ok) ((void)(ok),false)
#include "../project/ap/display_mode.inc"
#undef air_usb_demo
static const unsigned base=EPD_BURST|EPD_RAPID,btn=EPD_BURST;
static void paint(unsigned flags,unsigned duration)
{
    unsigned prev=activations;
    assert(epd_present(fb,flags) && activations==prev+1);
    compare();
    if(epd_last_rapid()!=!!duration)fprintf(stderr,"activation %u flags %x duration %u mode %x\n",activations,flags,duration,mode);
    assert(epd_last_rapid()==!!duration);
    if(duration)assert(last_units==duration && (mode==0xcc || mode==0x0c));
    else assert(mode==0xf7 || mode==0xff || mode==0xcf);
}
static void oracle(void)
{
    static uint8_t a[BADGE_FB_SIZE+3],b[BADGE_FB_SIZE+3];
    uint32_t seed=239912u;
    for(unsigned pass=0;pass<160;pass++){
        unsigned up=0,flip=0;
        unsigned p=pass%4,q=(pass/4)%4;
        for(unsigned z=0;z<BADGE_FB_SIZE;z++){
            seed=seed*1664525u+1013904223u;
            uint8_t x=(uint8_t)(seed>>21),y=(uint8_t)(seed>>9);
            if(pass%5==2)y=x;
            else if(pass%5==1)y=(uint8_t)~x;
            else if(pass%5==3 && z%33)y=x;
            a[p+z]=x;b[q+z]=y;
            for(int k=0;k<8;k++){
                flip+=((x^y)>>k)&1;
                up+=(!((x>>k)&1) && ((y>>k)&1));
            }
        }
        ink_delta_t f=ink_delta(a+p,b+q),r=ink_delta(b+q,a+p);
        assert(f.erased==up && f.flips==flip && r.flips==flip && r.erased+up==flip);
    }
    assert(ink_text((ink_delta_t){1919,9599},EPD_LIGHT)==EPD_LIGHT);
    assert(!ink_text((ink_delta_t){1920,9599},EPD_LIGHT));
    assert(!ink_text((ink_delta_t){1919,9600},EPD_STREAM));
    assert(!ink_factory((ink_delta_t){95999,191999},base));
    assert(ink_factory((ink_delta_t){96000,191999},base));
    assert(ink_factory((ink_delta_t){2000,192000},base));
    assert(!ink_factory((ink_delta_t){3839,19199},base|EPD_DEPTH));
    assert(ink_factory((ink_delta_t){3840,19199},base|EPD_DEPTH));
    assert(ink_factory((ink_delta_t){3000,19200},base|EPD_DEPTH));
    assert(!ink_drive(true,0,5));
    puts("PASS 160 unaligned frames, 61440000 dot comparisons, direction and threshold boundaries");
}
static void pages(void)
{
    /* The same number of activations can have very different ink costs. */
    memset(fb,0,sizeof fb);
    paint(EPD_CLEAN,0);assert(mode==0xf7);
    for(int i=0;i<40;i++){
        fb[i]^=1;
        paint(base|EPD_LIGHT,9);
        assert(epd_clean_wait(tick)==UINT32_MAX);
    }
    /* Reset, then erase 8x16000 black dots with other bits at rest. */
    memset(fb,0,sizeof fb);paint(EPD_CLEAN,0);
    tick=UINT32_MAX-800;
    for(unsigned i=0;i<8;i++){
        memset(fb+2000*i,255,2000);
        paint(base|EPD_LIGHT,16);
        if(i<7)assert(epd_clean_wait(tick)==UINT32_MAX);
    }
    assert(epd_clean_wait(tick)==1600u);
    uint32_t demand=tick;tick+=1400;
    assert(epd_service(tick,false)>0 && !armed);
    unsigned prev=activations;
    assert(epd_present(fb,base) && !epd_last_rapid() && activations==prev);
    assert(epd_clean_wait(tick)==demand+1600u-tick && epd_clean_wait(tick)<=200u);
    fb[8]^=8;
    paint(base|EPD_STREAM,12);
    assert(epd_clean_wait(tick)==1600);
    tick+=1599;
    assert(epd_clean_wait(tick)==1 && epd_clean_wait(tick+1)==0);
    tick++;
    paint(EPD_CLEAN,0);assert(mode==0xf7 && epd_clean_wait(tick)==UINT32_MAX);
    prev=activations;
    assert(epd_present(fb,btn) && activations==prev);
    /* A high coverage transition at a clean boundary needs stock
     * differential, not a redundant full. A prior short pulse requires F7. */
    memset(fb,0xff,sizeof fb);paint(base,0);assert(mode==0xff);
    fb[7]^=1;paint(base,16);
    memset(fb,0,sizeof fb);paint(base,0);assert(mode==0xf7);
    memset(fb,0xff,700);paint(base|EPD_DEPTH,0);assert(mode==0xff);
    fb[0]^=1;paint(base|EPD_DEPTH,16);
    memset(fb+700,0xff,2400);paint(base|EPD_DEPTH,0);assert(mode==0xf7);
    /* A BUSY fault cannot add erasures. Resync must perform a factory full. */
    skip_busy=true;fb[55]^=1;assert(!epd_present(fb,base));
    assert(!epd_last_rapid() && !power);
    skip_busy=false;paint(base,0);assert(mode==0xf7);
    puts("PASS 40 sparse updates, 128000 erasures, delayed F7 only after idle, wrap, duplicate, dense page, BUSY failure");
}
static void balanced(void)
{
    ink_delta_t d={3840,19199};
    assert(!ink_condition((ink_delta_t){3839,19199},base));
    assert(ink_condition(d,base));
    assert(ink_condition((ink_delta_t){0,19200},base));
    assert(!ink_condition((ink_delta_t){96000,120000},base));
    assert(!ink_condition((ink_delta_t){0,192000},base));
    assert(!ink_condition(d,btn) && !ink_condition(d,EPD_RAPID));
    const unsigned excluded[]={EPD_CLEAN,EPD_PLAY,EPD_DEPTH,EPD_LIGHT,EPD_STREAM,
        EPD_USB_READ,EPD_AWAKE_READ,EPD_AWAKE_CHAT};
    for(unsigned i=0;i<sizeof(excluded)/sizeof(*excluded);i++)
        assert(!ink_condition(d,base|excluded[i]));

    unsigned usb=base|EPD_USB_CACHE;
    memset(fb,0,sizeof fb);paint(EPD_CLEAN,0);
    tick=UINT32_MAX-115;
    memset(fb,255,480);paint(usb,16);
    assert(last_conditioned && epd_service(tick,false)==800u);
    unsigned before=luts;
    tick+=799;assert(epd_service(tick,false)==1 && armed);
    memset(fb+480,255,480);paint(usb,16);
    assert(last_conditioned && before==luts && mode==0x0c);
    tick+=800;assert(epd_service(tick,false)>5900 && power && !armed);
    memset(fb+960,255,480);paint(usb,16);
    assert(last_conditioned && before+1==luts && mode==0xcc);
    fb[0]^=1;paint(usb,16);
    assert(!last_conditioned && luts==before+2 && epd_service(tick,false)==180);
    memset(fb+1440,255,480);paint(usb,16);
    assert(last_conditioned && luts==before+3 && epd_service(tick,false)==800);
    memset(fb+1920,255,480);paint(usb|EPD_STREAM,16);
    assert(!last_conditioned && luts==before+4 && epd_service(tick,false)==180);
    memset(fb+2400,255,480);paint(usb,16);
    assert(last_conditioned && epd_service(tick,true)==UINT32_MAX && !power && !armed);
    paint(EPD_CLEAN,0);
    memset(fb,0,2401);paint(base,16); /* one tiny bit was dark */
    assert(last_conditioned && epd_service(tick,false)==180);
    tick+=180;assert(epd_service(tick,false)>0 && !armed);
    memset(fb,255,2400);skip_busy=true;
    assert(!epd_present(fb,usb) && !power && !epd_last_rapid());skip_busy=false;
    paint(usb,0);assert(mode==0xf7);
    puts("PASS balanced 2/2/16/1 mirrored WS, cache reload, 799/800 ms at wrap, sparse/reader/battery cutoff, power stop and BUSY recovery");
}
static void picture(void)
{
    assert(!ink_picture((ink_delta_t){38399,76799}));
    assert(ink_picture((ink_delta_t){38400,38400}) && ink_picture((ink_delta_t){0,76800}));
    memset(fb,0xff,sizeof fb);
    paint(EPD_CLEAN,0);
    tick=UINT32_MAX-531;memset(fb,0,9600);
    paint(base,16);assert(epd_clean_wait(tick)==1200);
    tick+=639;fb[4]^=16;
    paint(base|EPD_STREAM,12);assert(epd_clean_wait(tick)==1200);
    uint32_t deadline=tick+1200;tick+=531;
    unsigned n=activations;
    assert(epd_present(fb,base|EPD_STREAM) && activations==n);
    assert(epd_clean_wait(tick)==deadline-tick && epd_clean_wait(deadline)==0);
    paint(EPD_CLEAN,0);assert(epd_clean_wait(tick)==UINT32_MAX);
    memset(fb,255,4800);paint(base,16); /* the sparse bit makes 38399 */
    assert(epd_clean_wait(tick)==UINT32_MAX);
    memset(fb+4800,255,4800);paint(base,16); /* exactly 38400 */
    assert(epd_clean_wait(tick)==1200);
    paint(EPD_CLEAN,0);
    puts("PASS heavy picture on first erase, sparse tail, duplicate, timer wrap and one full clear");
}
static void markers(void)
{
    uint8_t prev[BADGE_FB_SIZE];
    unsigned counts[2]={0},flips[2]={0};
    app=(model_t){.page=ENV_PAGE,.view=DIRECTORY,.mv=3800,.status=1};
    for(unsigned quick=0;quick<=1;quick++){
        app.quick_pages=quick?40:0;
        for(unsigned i=0;i<=menu_size(false);i++){
            app.focus=menu_entry(false,i);
            ui_render(fb,&app);
            if(i){
                ink_delta_t d=ink_delta(prev,fb);
                counts[quick]+=d.erased;flips[quick]+=d.flips;
                if(quick)assert(d.erased>=200 && d.erased<1000 && d.flips<=2000);
            }
            memcpy(prev,fb,sizeof prev);
        }
    }
    assert(counts[1]<counts[0]/4 && flips[1]<flips[0]/4);
    app=(model_t){0};
    printf("PASS 8 directory moves, factory %u black to white / %u flips, quick %u / %u\n",counts[0],flips[0],counts[1],flips[1]);
}
static void boundary(void)
{
    app=(model_t){.page=GAME_PAGE,.view=MODULE_PLAY,.status=1,.mv=3810,.now=tick};
    for(unsigned i=0;i<3;i++){
        app.quick_profile=i;app.quick_pages=40;
        assert(paint_mode(true)==EPD_BURST);
        assert(paint_mode(false)==EPD_BURST);
    }
    puts("PASS TF game modules always use the factory waveform");
}
static void gallery_contrast(void)
{
    app=(model_t){.page=ENV_PAGE,.view=ROOT};
    assert(passive_sensor_page());
    app.view=TREND;assert(passive_sensor_page());
    app.view=TRIM_COMPARE;assert(!passive_sensor_page());
    app.page=NOSE_PAGE;app.view=ROOT;assert(passive_sensor_page());
    app.music=1;assert(!passive_sensor_page());
    app.music=0;app.view=HP_RESULT;assert(!passive_sensor_page());
    app.page=CARD_PAGE;app.view=ROOT;assert(!passive_sensor_page());
    app=(model_t){.page=ENV_PAGE,.view=ROOT,.mv=3810,.status=1,.photo_count=2};
    ui_render(fb,&app);paint(EPD_CLEAN,0);
    for(unsigned fast=0;fast<=1;fast++){
        app.quick_pages=fast?10:0;
        app.page=CARD_PAGE;app.photo=0;app.view=ROOT;
        assert(photo_role()==EPD_PHOTO_INDEX);
        assert(paint_mode(true)&EPD_USB_CACHE);
        app.status=0;assert(!(paint_mode(true)&EPD_USB_CACHE));app.status=1;
        ui_render(fb,&app);unsigned p=paint_mode(true)|photo_role();
        unsigned lut0=luts;
        paint(p|EPD_BASE_PASS,0);
        assert((mode==0xff || mode==0xcf) && !epd_last_full());
        assert(epd_clean_wait(tick)==UINT32_MAX && epd_base_wait(tick)==UINT32_MAX);
        unsigned n=activations;
        assert(epd_present(fb,p) && activations==n);
        if(!fast){
            app.mv=3930;
            ui_render(fb,&app);paint(p,0);assert(mode==0xff || mode==0xcf);
            app.photo=1;ui_render(fb,&app);paint(p,0);assert(mode==0xff || mode==0xcf);
        }
        app.view=ALBUM;assert(photo_role()==EPD_PHOTO_FULL);
        ui_render(fb,&app);paint(paint_mode(true)|photo_role(),0);
        assert(mode==0xff || mode==0xcf);
        /* A cold controller must be reseeded with both planes. The
         * retained software history permits an ordinary difference. */
        epd_service(tick,true);
        app.view=ROOT;ui_render(fb,&app);paint(p,0);
        assert(mode==0xff && !epd_last_full() && !epd_last_rapid());
        for(unsigned i=0;i<6u;i++){
            memset(fb,(i&1)?0xff:0,sizeof fb);
            paint(p|EPD_BASE_PASS,0);
            assert((mode==0xff || mode==0xcf) && !epd_last_full());
            assert(epd_base_wait(tick)==UINT32_MAX);
        }
        assert(luts==lut0);
        epd_service(tick,true);
        app.view=ROOT;app.page=ENV_PAGE;
        assert(!photo_role());
        ui_render(fb,&app);paint(paint_mode(true)|photo_role(),0);assert(mode==0xf7);
        assert(epd_clean_wait(tick)==UINT32_MAX);
    }
    app.quick_pages=0;app.page=CARD_PAGE;app.view=DIRECTORY;assert(!photo_role());
    app.view=ROOT;app.music=1;assert(!photo_role());app.music=0;
    ui_render(fb,&app);skip_busy=true;
    assert(!epd_present(fb,paint_mode(true)|photo_role()) && !power);
    skip_busy=false;paint(paint_mode(true)|photo_role()|EPD_BASE_PASS,0);assert(mode==0xf7);
    assert(epd_base_wait(tick)==UINT32_MAX);
    paint(EPD_CLEAN|photo_role()|EPD_BASE_PASS,0);
    assert(mode==0xf7 && epd_base_wait(tick)==UINT32_MAX);
    app.page=ENV_PAGE;ui_render(fb,&app);paint(paint_mode(true)|photo_role(),0);
    assert(mode==0xf7);
    puts("PASS gallery: single stock differential on entry, slides, album, cold RAM, dense frames and quick preference; F7 on exit, explicit clean and BUSY recovery");
}
int main(void)
{
    no_cache=false;oracle();markers();assert(!end_trial());
    for(unsigned x=0;x<2;x++){
        swap=x!=0;delayed=swap;
        pages();balanced();picture();boundary();gallery_contrast();
    }
    assert(!in_flight && late_packets>0);
    puts("PASS 3.0.5 contrast policy on both RAM models. No optical inference.");
    return 0;
}
