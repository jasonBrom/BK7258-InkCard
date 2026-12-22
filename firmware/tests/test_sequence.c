/* Long, deterministic mixed-use run. The in-memory host drives actions
 * only. Production controller, UI, pixel packing and two RAM behaviours. */
#define main display_component_test
#include "test_display.c"
#undef main
#include "../tools/preview/preview.c"
#define app m
#define air_usb_demo(enabled) ((void)(enabled),false)
#include "../project/ap/display_mode.inc"
#undef air_usb_demo
#undef app

static uint32_t rng=0xac19092u,submitted,repeated,fast_frames;
static uint64_t boxes_checked,bytes_checked;
static unsigned cases,battery_frames,usb_frames,book_rows,short_frames;
static unsigned page_visits[64],view_visits[64],tool_counts[16];
static unsigned choose(unsigned n){
    rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
    return (rng>>1)%n;
}
#ifdef INK_LAYOUT_TEST
static struct {int x,y,w,h;char name[64];} rects[96];
static unsigned nrect;
void ink_bounds(int x,int y,int w,int h,const char *name){
    if(!w)return;
    assert(x>=0 && y>=0 && x+w<=480 && y+h<=800 && nrect<96);
    for(unsigned i=0;i<nrect;i++){
        if(x<rects[i].x+rects[i].w && rects[i].x<x+w &&
           y<rects[i].y+rects[i].h && rects[i].y<y+h){
            fprintf(stderr,"UI %u/%u visit %u overlaps %s (%d %d %d %d) with %s (%d %d %d %d)\n",
                m.page,m.view,cases,name,x,y,w,h,rects[i].name,rects[i].x,rects[i].y,rects[i].w,rects[i].h);
            abort();
        }
    }
    rects[nrect].x=x;rects[nrect].y=y;rects[nrect].w=w;rects[nrect].h=h;
    snprintf(rects[nrect].name,64,"%s",name);nrect++;boxes_checked++;
}
#endif
static void draw(void){
    cases++;
    assert((unsigned)m.page<64 && (unsigned)m.view<64);
    page_visits[m.page]++;view_visits[m.view]++;
    if(m.page==VOICE_PAGE && (unsigned)fixture_progress<16)tool_counts[fixture_progress]++;
    if(m.status&1u)usb_frames++;else battery_frames++;
    if(approval_screen() && m.quick_pages)end_trial();
    assert(!bench.stage);
    (void)bench_step(false,false,false);
    if(m.view==PLAY && m.trail.speed && (trail_limit(&m.trail) ||
        badge_due(m.now,m.trial_until)))end_trial();
    (void)app_trial_status(&m);
    if(m.view==READING)book_rows++;
#ifdef INK_LAYOUT_TEST
    nrect=0;
#endif
    memcpy(fb,(void*)ink_frame(),sizeof fb);
    unsigned mode=paint_mode(true);
    if(mode&EPD_BURST)mode|=awake_mode(net_online());
    if(approval_screen())assert(!(mode&EPD_RAPID));
    if(mode&EPD_RAPID)fast_frames++;
    if(mode&EPD_SPRITES)short_frames++;
    if(mode&(EPD_AWAKE_READ|EPD_AWAKE_CHAT))assert(!(m.status&1u) && wifi);
    swap=choose(2);delayed=choose(4)==0;
    payload=0;
    unsigned count=activations;
    assert(epd_present(fb,mode));
    /* Reference samples every panel pixel using inverse portrait mapping.
     * Do not assume RAM alternation is consistent from frame to frame. */
    compare();
    if(activations!=count)submitted++;else repeated++;
    bytes_checked+=payload;
    if(m.quick_pages && epd_last_rapid())--m.quick_pages;
    if(active_game() && m.trail.needs_base){
        assert(!(mode&EPD_RAPID));
        trail_base_ready(&m.trail,m.now);
    }
    if(m.view==PLAY && m.trail.speed && epd_last_rapid())
        trail_presented(&m.trail,tick,(mode&EPD_PLAY) && m.trail.frames>0);
    (void)epd_before_wait(tick,awake_mode(net_online())!=0);
    if(m.page!=BOOK_PAGE || m.view!=READING)ui_ahead_stop();
    else for(unsigned i=0,n=choose(20);i<n&&ui_ahead_step();i++){}
}
static void advance_time(unsigned ms){
    tick+=ms;
    (void)epd_service(tick,false);
    if(ms>260)m.now+=ms-260;
    (void)ink_step(ms);
}
static void crossover(void){
    static const unsigned seq[]={5,4,6,8,7,13,11,10,12,14,16,3,2,1,9,15};
    ink_key(KEY_HOME);
    for(unsigned i=0;i<sizeof seq/sizeof *seq;i++){
        ink_scene(seq[i]);draw();
        unsigned len=seq[i]==11?55:seq[i]==4||seq[i]==5?35:7;
        for(unsigned j=0;j<len;j++){
            if(seq[i]==11 && j==38)ink_key(KEY_OK);
            advance_time(seq[i]==11?25:255);draw();
        }
    }
    ink_key(KEY_HOME);
}
static void vector(unsigned i){
    unsigned n=choose(100);
    if(!(i%2400)){crossover();return;}
    if(!(i%1553)){
        epd_service(tick,true);tick=UINT32_MAX-93u;ink_key(KEY_HOME);
        m.now=UINT32_MAX-93u;ink_show(choose(13));
    }else if(n<7){
        epd_service(tick,true);
        ink_power(choose(3));wifi=choose(10)>3;
    }else if(n<14)ink_show(choose(14));
    else if(n<19)ink_scene(1+choose(16));
    else if(n<21)ink_pressure(100100+choose(1400));
    else if(n<81){
        const unsigned keys[]={1,2,2,1,3,3,4,5,6,7};
        ink_key(keys[choose(sizeof keys/sizeof *keys)]);
    }else if(n==81 && m.view==ROOT){
        m.quick_profile=choose(3);m.quick_pages=40;m.trial_until=m.now+90000;
    }
    const unsigned dt[]={16,25,48,100,208,325,450,1760,2481,4280,17822,56100};
    advance_time(dt[choose(sizeof dt/sizeof *dt)]);
    draw();
}
int main(int argc,char **argv){
    unsigned n=argc==2?(unsigned)strtoul(argv[1],NULL,10):1200u;
    assert(n>=200 && n<=1000000u);
    no_cache=false;ink_start();
    for(unsigned i=0;i<n;i++)vector(i);
    ink_key(KEY_HOME);ui_ahead_stop();
    assert(epd_service(tick,true)==UINT32_MAX && !power && !active && !in_flight);
    unsigned pages=0,views=0,stages=0;
    for(unsigned j=0;j<64;j++){pages+=!!page_visits[j];views+=!!view_visits[j];}
    for(unsigned j=0;j<16;j++)stages+=!!tool_counts[j];
    assert(submitted+repeated==cases && submitted>n/4 && late_packets && partial_windows);
    assert(usb_frames && battery_frames && pages==7 && views>=14 && stages>=4 && fast_frames);
    printf("PASS simulated sequence %u steps, %u redraws, %u active, %u duplicates, %u pages, %u views, %u voice stages\n",
        n,cases,submitted,repeated,pages,views,stages);
    printf("PASS %u USB, %u battery, %u fast requests, %u sprite requests, %u reading, %llu label checks\n",
        usb_frames,battery_frames,fast_frames,short_frames,book_rows,(unsigned long long)boxes_checked);
    printf("PASS %llu bytes on simulated panel, %u partial planes, %u delayed SPI completions, %llu pixels identical\n",
        (unsigned long long)bytes_checked,partial_windows,late_packets,(unsigned long long)cases*384000u);
    puts("No physical display, network, microphone, speaker, NFC, serial link or storage card accessed.");
    return 0;
}
