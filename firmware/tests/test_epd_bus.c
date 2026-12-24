/* Common bus mock, separate executable so a fault can't poison other suites. */
#define main display_suite
#include "test_display.c"
#undef main

static const unsigned sensor=EPD_BURST|EPD_USB_CACHE|EPD_SENSOR;

static void transaction(void)
{
    memset(fb,255,sizeof fb);
    tick=UINT32_MAX-379u;
    unsigned n=activations;
    assert(epd_present(fb,sensor|EPD_CLEAN|EPD_BASE_PASS));
    tick+=12;
    assert(epd_base_poll(tick,true,NULL));
    assert(activations==n+2 && !luts);
    for(unsigned i=0;i<6;i++){
        tick+=5000u;
        /* Last RAM write and final display range have distinct origins. */
        fb[60*41+1]^=1;
        fb[60*351+44]^=64;
        fb[60*679+59]^=128;
        n=activations;add_noise=true;noise_sent=false;
        assert(epd_present(fb,sensor));
        assert(noise_sent && activations==n+1 && power && mode==0xff);
        compare();
        assert(!memcmp(ram[0],glass,sizeof glass) && !memcmp(ram[1],glass,sizeof glass));
        add_noise=false;
        assert(epd_present(fb,sensor) && activations==n+1);
    }
    epd_service(tick,true);
    /* A cold differential still writes the complete old and new planes. */
    fb[80]^=8;
    unsigned bytes=payload;
    assert(epd_present(fb,sensor) && mode==0xff);
    assert(payload-bytes==2*BADGE_FB_SIZE);
    compare();

    /* Gallery is one stock drive. Return to text and the base pass
     * must each arm at the beginning of the full native screen. */
    memset(fb+1200,0,35000);
    n=activations;
    assert(epd_present(fb,EPD_BURST|EPD_PHOTO_INDEX) && activations==n+1);
    assert(mode!=0xf7 && !epd_last_rapid());
    compare();
    memset(fb+1200,255,35000);
    assert(epd_present(fb,sensor|EPD_BASE_PASS) && mode==0xf7);
    tick+=12;bytes=payload;
    assert(epd_base_poll(tick,true,NULL) && mode==0xff && payload==bytes);
    assert(!luts);
    compare();
    epd_service(tick,true);
}
/* The first 48 activations can also be built against the earlier
 * display.c for an identical stimulus. No dependency on idle_sync. */
static void stock_trace(void)
{
    allow_narrow=true;no_cache=false;simulate_busy=825;
    for(unsigned i=0;i<4;i++){
        delayed=i&1;swap=i&2;
        transaction();
    }
    printf("EPD bus: %u activations, %u mismatched origins, %u not re-armed, "
           "%u bytes while BUSY, SPI requested %u Hz\n",
           activations,wrong_origin,no_arm,busy_bytes,bus_hz);
    fflush(stdout);
}
#ifdef INK_TRACE_ONLY
int main(void)
{
    stock_trace();
    return 0;
}
#else
static void split_columns(void)
{
    unsigned state=22283331u;
    simulate_busy=825;swap=true;delayed=true;
    memset(fb,255,sizeof fb);
    assert(epd_present(fb,sensor|EPD_CLEAN));
    for(unsigned y=64;y<128;y++){
        fb[60*y+1]^=255;
        fb[60*y+58]^=255;
    }
    unsigned b=payload,n=activations;
    uint32_t spent,count;
    uint64_t ms=epd_drive_ms(&spent);
    assert(epd_present(fb,sensor));
    uint64_t next=epd_drive_ms(&count);
    assert(count==spent+1 && next>=ms+800);
    assert(epd_present(fb,sensor));
    assert(epd_drive_ms(&count)==next && count==spent+1);
    assert(activations==n+1 && payload-b==3*2*64);
    compare();
    /* Deltas at opposite corners, the 239/240 seam, and groups of
     * sensor glyphs. Interleave unmirrored changes and idle expiry. */
    for(unsigned j=0;j<420;j++){
        swap=j%3!=0;delayed=j%5!=0;
        unsigned z=1+j%15;
        for(unsigned k=0;k<z;k++){
            state=1664525u*state+1013904223u;
            unsigned y=8u*((state>>20)%100u),x=(state>>4)%60u;
            if(!k)x=(unsigned[]){0,29,30,59}[j%4];
            for(unsigned a=0;a<8;a++){
                fb[60*(y+a)+x]^=(uint8_t)(state>>(a*3));
                fb[60*(y+a)+59-x]^=(uint8_t)(1u<<a);
            }
        }
        if(j%47==0)epd_service(tick,true);
        n=activations;
        assert(epd_present(fb,j%13?sensor:EPD_BURST));
        assert(!epd_last_full() && activations-n<=1);
        compare();
        b=payload;
        assert(epd_present(fb,sensor) && payload==b);
    }
    epd_service(tick,true);
    puts("PASS seam 239/240, 384-byte double-column update, 420 mixed frames with swap and cache expiry");
}
static void reverse_tile(void)
{
    for(unsigned y=16;y<32;y++)for(unsigned x=4;x<8;x++)fb[60*y+x]^=255;
}
static void preview(void)
{
    const unsigned automatic=sensor|EPD_PASSIVE|EPD_BASE_PASS;
    for(unsigned test=0;test<4;test++){
        tick=UINT32_MAX-140000u;
        simulate_busy=823;swap=test&1;delayed=test&2;
        memset(fb,255,sizeof fb);
        assert(epd_present(fb,sensor|EPD_CLEAN));
        unsigned start=tick;
        for(unsigned k=0;k<7;k++){
            tick+=6000;reverse_tile();
            assert(epd_present(fb,automatic) && !epd_last_full());
        }
        /* Consume the panel sleep delay long before sampling the
         * exact 299999/300000 ms boundary. */
        tick+=10000;epd_service(tick,false);
        tick=start+299999u;
        unsigned n=activations;
        assert(epd_present(fb,automatic) && n==activations);
        if(test)tick++;
        assert(!epd_air_care(tick));
        reverse_tile();
        if(test==3){
            /* The diagnostic test forces the sensor-role bits onto
             * a real role change. A photo must never inherit care. */
            assert(epd_present(fb,automatic|EPD_PHOTO_INDEX));
            assert(!epd_last_full() && activations==n+1);
        }else{
            assert(epd_present(fb,test==1?sensor:automatic));
            assert(activations==n+1 && epd_last_full()==(test==2));
            assert(mode==(test==2?0xf7:0xff));compare();
        }
        if(test==2){
            tick+=47;unsigned before=payload;
            assert(epd_base_poll(tick,true,NULL) && payload==before);
            assert(epd_service(tick+6000u,false)==800);
            tick+=6000;fb[60*12+34]^=128;
            assert(epd_present(fb,automatic) && mode==0xff);
            assert(payload-before==3);
            assert(!epd_air_care(tick+300000u));
            compare();
        }else assert(epd_base_wait(tick)==UINT32_MAX);
        epd_service(tick,true);
    }
    /* Across different tiles the global transition count can trip
     * first. Ensure that only a successful full clears the debt. */
    memset(fb,255,sizeof fb);
    assert(epd_present(fb,sensor|EPD_CLEAN));
    unsigned first=tick;
    for(unsigned j=0;j<5;j++){
        tick=first+300000u+10000u*j;
        for(unsigned i=0;i<sizeof fb;i++)fb[i]^=(i%5u==j)?255:0;
        assert(epd_present(fb,automatic) && epd_last_full()==(j==4));
        compare();
    }
    epd_service(tick,true);
    puts("PASS projected tile and whole-panel budgets, duplicate frames, 5-minute floor, timer wrap, manual input and gallery exclusion");
}
static void idle_stripes(void)
{
    const unsigned usb=EPD_BURST|EPD_USB_CACHE;
    const unsigned book=usb|EPD_USB_READ,gallery=usb|EPD_PHOTO_INDEX;
    for(unsigned i=0;i<=25;i++){
        tick=UINT32_MAX-1910u;
        simulate_busy=820;swap=i&1;delayed=i&2;
        memset(fb,255,sizeof fb);
        assert(epd_present(fb,usb|EPD_CLEAN));
        assert(epd_idle_sync(tick)==UINT32_MAX);
        unsigned role=i%3?book:gallery;
        memset(fb,0,sizeof fb);
        assert(epd_present(fb,role) && !epd_last_full());
        unsigned n=activations,at=tick,b=payload;
        assert(epd_idle_sync(tick)==210 && epd_idle_sync(tick+209)==1);
        assert(payload==b);
        tick+=210;
        for(unsigned j=1;j<=i;j++){
            unsigned delay=epd_idle_sync(tick);
            assert(payload-b==j*3840u && activations==n && !armed && power);
            assert(delay==(j==25?UINT32_MAX:28u));
            tick+=28;
        }
        if(i==25)assert(!memcmp(ram[0],glass,sizeof glass) && !memcmp(ram[1],glass,sizeof glass));
        assert(epd_service(tick,false)==(role==book?45000u:6800u)-(tick-at));
        /* Turn the page after every possible stripe, including 0 and 25.
         * The next write may see a completely different RAM swap rule. */
        swap=!swap;
        fb[0]^=64;fb[59]^=1;fb[47999]^=32;
        unsigned old=sent_before;
        assert(epd_present(fb,role) && activations==n+1 && !epd_last_full());
        if(i==25)assert(sent_before==old);
        compare();
        epd_service(tick,true);
        b=payload;
        assert(epd_idle_sync(tick+1000)==UINT32_MAX && payload==b && !power);
    }

    /* No background SPI on battery or after the USB lease. */
    memset(fb,255,sizeof fb);assert(epd_present(fb,EPD_CLEAN));
    fb[88]^=8;
    assert(epd_present(fb,EPD_BURST|EPD_AWAKE_READ));
    assert(epd_idle_sync(tick+600)==UINT32_MAX);
    fb[22]^=8;
    assert(epd_present(fb,gallery));
    unsigned b=payload;
    tick+=6800;assert(epd_idle_sync(tick)==UINT32_MAX && payload==b);
    epd_service(tick,false);assert(!power);
    assert(epd_present(fb,book) && epd_last_full());

    /* A failed transfer discards controller RAM only. A bad PSRAM CRC
     * invalidates the glass history too. Neither may issue a second drive. */
    for(unsigned fail=0;fail<2;fail++){
        fb[47393]^=64;
        assert(epd_present(fb,book) && !epd_last_full());
        unsigned n=activations;
        if(fail)cache[13]^=1;
        else fail_after_activation=n;
        tick+=300;
        assert(epd_idle_sync(tick)==UINT32_MAX && !power && activations==n);
        fail_after_activation=0;
        fb[101]^=4;b=payload;
        assert(epd_present(fb,book) && epd_last_full()==!!fail);
        assert(payload-b==2*BADGE_FB_SIZE);
        compare();
    }
    epd_service(tick,true);
    puts("PASS 26 idle-stripe interruptions, 3840-byte cap, RAM swap, CRC, SPI failure, battery and USB expiry");
}
/* Do not drive the glass or start background stripes while a user
 * looks at a USB-powered cover. Release on expiry or a supply edge. */
static void shelf_lease(void)
{
    enum { LEASE=EPD_BURST|EPD_USB_CACHE, READ=LEASE|EPD_USB_READ };
    for(unsigned pattern=0;pattern<4;pattern++)for(unsigned t=0;t<5;t++){
        static const uint32_t waits[]={4100,6799,6800,2101,4100};
        epd_service(tick,true);
        tick=UINT32_MAX-3200u;
        swap=pattern&1;delayed=pattern&2;
        memset(fb,255,sizeof fb);
        assert(epd_present(fb,LEASE|EPD_CLEAN));
        fb[201]=0x22;
        bool battery=t==3,unplug=t==4,warm=t<2;
        assert(epd_present(fb,battery?EPD_BURST:LEASE));
        unsigned n=activations,b=payload;
        assert(epd_service(tick,false)==(battery?2100u:6800u));
        tick+=210;
        assert(epd_idle_sync(tick)==UINT32_MAX && activations==n && payload==b);
        tick+=waits[t]-210u;
        assert((epd_service(tick,unplug)!=UINT32_MAX)==warm);
        assert(power==warm && activations==n && payload==b);
        fb[2031]^=77;
        assert(epd_present(fb,(unplug || battery)?EPD_BURST:READ));
        assert(activations==n+1 && !epd_last_full());
        assert(warm?payload-b<1024u:payload-b==2u*BADGE_FB_SIZE);
        compare();
        assert(epd_service(tick,false)==((unplug || battery)?2100u:45000u));
    }
    epd_service(tick,true);
    delayed=swap=false;
    puts("PASS shelf to text, expiry, power edge, no extra drive or stripe, rollover");
}

/* Interleaved columns with holes frequently make a saved partial
 * plane narrower than the next page. Interrupting an arbitrary stripe
 * must retain all debt outside that stripe without forcing a clear. */
static void sparse_interrupts(void)
{
    const unsigned usb=EPD_USB_READ|EPD_BURST|EPD_USB_CACHE;
    unsigned rand32=0x843977afu;
    memset(fb,255,sizeof fb);
    assert(epd_present(fb,usb|EPD_CLEAN));
    for(unsigned f=0;f<320;f++){
        delayed=f%3!=0;swap=f%5!=0;
        for(unsigned i=0;i<10u+f%23u;i++){
            rand32=1664525u*rand32+1013904223u;
            unsigned band=(rand32>>16)%100u;
            unsigned col=(rand32>>6)%60u;
            fb[band*480+(rand32%8)*60+col]^=1u<<(rand32>>29);
        }
        /* Touch first/last edge and at least one bit which cannot
         * cancel. Some deltas will be too wide for the mirror path. */
        fb[(f&1)?0:47999]^=255;
        unsigned n=activations;
        assert(epd_present(fb,usb) && !epd_last_full() && activations==n+1);
        compare();
        tick+=210;
        unsigned steps=f%27u;
        for(unsigned j=0;j<steps;j++){
            unsigned bytes=payload;
            unsigned rest=epd_idle_sync(tick);
            assert(payload-bytes<=3840 && activations==n+1);
            if(rest==UINT32_MAX){
                assert(!memcmp(ram[0],glass,sizeof glass));
                assert(!memcmp(ram[1],glass,sizeof glass));
                break;
            }
            assert(rest==28);tick+=rest;
        }
        if(f%7==0){
            fb[60*158+f%60]^=2;
            assert(epd_present(fb,sensor) && !epd_last_full());
            assert(epd_idle_sync(tick+300)==UINT32_MAX);
            compare();
        }
    }
    epd_service(tick,true);
    puts("PASS 320 sparse stripe interruptions and sensor handoffs");
}
/* Pass the actual cached UI snapshots through the SPI parser and its
 * independent, native-coordinate panel. A framebuffer comparison alone
 * would miss a bad window, stale previous plane or wrong activation. */
static void prose_turns_test(void)
{
    const unsigned book=EPD_BURST|EPD_USB_CACHE|EPD_USB_READ|EPD_PROSE;
    allow_narrow=true;simulate_busy=820;no_cache=false;
    memset(fb,255,sizeof fb);
    assert(epd_present(fb,book|EPD_CLEAN));
    memset(fb+480*12,0,3*480);
    memset(fb+480*16,0,3*480);
    assert(epd_present(fb,book) && !epd_last_full());compare();
    unsigned b=payload,n=activations;
    assert(epd_idle_sync(tick)==60);tick+=60;
    assert(epd_idle_sync(tick)==10);tick+=10;
    assert(epd_idle_sync(tick)==UINT32_MAX);
    assert(payload-b==2*6*480 && activations==n);
    assert(!memcmp(ram[0],glass,sizeof glass) && !memcmp(ram[1],glass,sizeof glass));
    memset(fb,255,sizeof fb);
    assert(epd_present(fb,book|EPD_CLEAN));
    for(unsigned i=1;i<=12;i++){
        tick+=6000;
        memset(fb+480*12,(i&1u)?0:255,480*32);
        n=activations;
        assert(epd_present(fb,book) && epd_last_full()==(i==12));
        assert(activations==n+1);compare();
        assert(epd_present(fb,book) && activations==n+1);
    }
    epd_service(tick,true);allow_narrow=false;
    puts("PASS prose mirror leading skipped, both RAM planes, duplicate, work budget and one stock drive per turn");
}
static void snapshot(const char *file)
{
    FILE *f=fopen(file,"rb");
    assert(f && fread(fb,1,sizeof fb,f)==sizeof fb);
    assert(fgetc(f)==EOF && !ferror(f));
    fclose(f);
}
static void mirrored_ui(void)
{
    compare();
    assert(!memcmp(ram[0],glass,sizeof glass));
    assert(!memcmp(ram[1],glass,sizeof glass));
}
static void rendered_transition(void)
{
    allow_narrow=true;no_cache=false;simulate_busy=824;
    for(unsigned test=0;test<4;test++){
        swap=test&1;delayed=test&2;
        tick=UINT32_MAX-7000u;
        snapshot("desk_151.raw");
        assert(epd_present(fb,sensor|EPD_CLEAN|EPD_BASE_PASS) && mode==0xf7);
        tick+=12;
        assert(epd_base_poll(tick,true,NULL) && mode==0xff);
        mirrored_ui();
        unsigned start=activations;
        tick+=5000;
        snapshot("desk_138.raw");
        assert(epd_present(fb,sensor) && mode==0xff && activations==start+1);
        /* Logical IAQ label [248,464) x [140,212) in portrait
         * becomes [588,660) x [16,232) in the native address space. */
        assert(act_x0<660 && act_x1>=588 && act_y0<232 && act_y1>=16);
        mirrored_ui();
        unsigned label_bytes=payload;
        tick+=5000;
        snapshot("desk_138_next.raw");
        assert(epd_present(fb,sensor) && mode==0xff && activations==start+2);
        assert(act_x1<588); /* humidity, TVOC & eCO2 are below the label */
        mirrored_ui();
        assert(payload>label_bytes);
        unsigned total=payload;
        assert(epd_present(fb,sensor) && payload==total && activations==start+2);
        /* Return home after a photo. Try four stages of the deferred copy. */
        snapshot("02photo.raw");
        const unsigned photo=EPD_BURST|EPD_USB_CACHE|EPD_PHOTO_INDEX;
        assert(epd_present(fb,photo) && mode!=0xf7 && activations==start+3);
        compare();
        tick+=210;
        for(unsigned i=0;i<test*9u;i++){
            unsigned rest=epd_idle_sync(tick);
            if(rest==UINT32_MAX)break;
            tick+=rest;
        }
        if(test==3)mirrored_ui();
        snapshot("desk_138_next.raw");
        assert(epd_present(fb,sensor|EPD_BASE_PASS) && mode==0xf7);
        tick+=12;total=payload;
        assert(epd_base_poll(tick,true,NULL) && payload==total && activations==start+5);
        mirrored_ui();
        epd_service(tick,true);
    }
    assert(!busy_bytes && !wrong_origin && !no_arm && !luts);
    puts("PASS rendered IAQ 151 -> 138 -> lower fields only, photo and return, 4 RAM/IRQ cases");
}
int main(int argc,char **argv)
{
    if(argc==2){
        assert(!strcmp(argv[1],"--rendered"));
        rendered_transition();return 0;
    }
    assert(argc==1);
    stock_trace();
    assert(!busy_bytes && !wrong_origin && !no_arm);
    assert(bus_hz && bus_hz<=12500000u);

    assertion_delay=14;
    tick=UINT32_MAX-60u;
    assert(epd_present(fb,sensor|EPD_CLEAN));
    assert(badge_due(tick,busy_release));
    compare();
    assertion_delay=0;
    /* Warm panel unexpectedly busy: no command, even sleep, until reset. */
    assert(epd_present(fb,sensor|EPD_CLEAN));
    unsigned p=packets,n=activations;
    stuck=true;fb[37]^=1;
    assert(!epd_present(fb,sensor) && !power);
    assert(activations==n && packets==p && !busy_bytes);
    stuck=false;
    assert(epd_present(fb,sensor) && mode==0xf7);
    compare();
    stuck=true;p=packets;
    epd_service(tick,true);
    assert(!power && p==packets && !busy_bytes);
    stuck=false;
    fb[41]^=2;
    assert(epd_present(fb,sensor) && mode==0xf7);compare();
    epd_service(tick,true);
    split_columns();preview();idle_stripes();sparse_interrupts();shelf_lease();prose_turns_test();
    assert(!busy_bytes && !wrong_origin && !no_arm);
    puts("PASS stock display range, re-arm, delayed rise, one-tick low glitches, idle BUSY, clock wrap and recovery");
    return 0;
}
#endif
