/* Drop one SPI submission or completion at each call in a real driver
 * transaction. No hardware access. Simulated controller writes occur even
 * when the completion IRQ is lost. Start the next test with a cold panel. */
#define board_output fixture_output
#define bk_spi_write_bytes_async fixture_write
#define main original_display_suite
#include "test_display.c"
#undef main
#undef bk_spi_write_bytes_async
#undef board_output

enum path { COLD, WARM, BASE, DRAIN, DROP, PHOTO, RETIRED, CARE, PREDICT, RETURN, END };
static const char *label[END]={"cold-F7","warm-FF","base-FF","mirror","sleep","photo-CF",
    "sleep-FF","care-F7","predict-F7","return-F7"};
static bool inject,lost,hit;
static unsigned missing,slot,cut,began,off_count,soft_count,enabled;
static unsigned init_mask;
static bool measure;
static uint32_t t0,first_drive;
int bk_spi_write_bytes_async(spi_id_t id,const void *p,uint32_t n)
{
    if(!dc){
        uint8_t op=*(const uint8_t *)p;
        if(op==0x12){soft_count++;init_mask=0;}
        if(op==0x20 && measure)first_drive=tick-t0;
    }else if(cmd==0x18 && n==1 && *(const uint8_t*)p==0x80)init_mask|=1;
    else if(cmd==0x0c && n==5 && !memcmp(p,(const uint8_t[]){0xae,0xc7,0xc3,0xc0,0x80},5))init_mask|=2;
    else if(cmd==0x01 && n==3 && !memcmp(p,(const uint8_t[]){0xdf,1,2},3))init_mask|=4;
    else if(cmd==0x11 && n==1 && *(const uint8_t*)p==3)init_mask|=8;
    if(!inject || ++slot!=missing)return fixture_write(id,p,n);
    assert(!hit);
    hit=true;
    if(!lost)return -1;
    assert(!delayed);
    missing_tx=true;
    int rc=fixture_write(id,p,n);
    missing_tx=false;
    return rc;
}
void board_output(unsigned pin,bool high)
{
    if(pin==PIN_EPD_EN){
        if(high)enabled++;
        else off_count++;
    }
    if(pin==PIN_EPD_EN && !high && driving && simulate_busy && !badge_due(tick,busy_release)){
        cut++;
    }
    fixture_output(pin,high);
}
/* Only the independent test setup clears the one-boot base-failure
 * latch. Check it before resetting. Use the production state machine. */
#include "display.c"
static void reset_case(void)
{
    inject=false;
    epd_service(tick,true);
    assert(!power && !active && !base_pending && !in_flight);
    assert(!wrong_origin && !no_arm && !armed && !busy_bytes && !luts);
    base_disabled=false;
    cut=slot=0;hit=false;
    memset(fb,0,sizeof fb);
    lost=false;
}
enum { HOME=EPD_SENSOR|EPD_PASSIVE|EPD_BURST|EPD_USB_CACHE,
       BOOK=EPD_BURST|EPD_USB_CACHE|EPD_USB_READ,
       PIC=EPD_BURST|EPD_USB_CACHE|EPD_PHOTO_FULL };
static void prime(enum path which)
{
    memset(fb,255,sizeof fb);
    for(unsigned k=0;k<sizeof fb;k+=43)fb[k]=(uint8_t)k;
    assert(epd_present(fb,HOME|EPD_CLEAN|(which==BASE?EPD_BASE_PASS:0)));
    if(which==BASE){tick+=12;return;}
    if(which==DROP)return;
    if(which==PHOTO || which>=CARE){
        fb[241]^=3;
        assert(epd_present(fb,HOME));
        assert(mode==0xff);
    }
    if(which==RETIRED){epd_service(tick,true);assert(!power);}
    if(which==WARM || which==RETIRED){
        for(unsigned i=0;i<19;i++){
            fb[60*(94+i)+2]^=35;
            fb[60*(94+i)+56]^=89;
            fb[60*(510+i)+25]^=17;
        }
    }else{
        for(unsigned j=0;j<sizeof fb;j++)fb[j]^=0x55;
    }
    if(which==RETURN){
        assert(epd_present(fb,PIC) && power);
        tick+=211;
        while(epd_idle_sync(tick)!=UINT32_MAX)tick+=28;
        assert(!repair.armed);
        memset(fb,0,sizeof fb);
    }
    if(which==PREDICT){
        stock_full_at=tick-310000u;
        tick+=5000;
    }
    if(which==DRAIN){
        assert(epd_present(fb,BOOK) && power);
        tick+=211;
    }
}
static void trial(enum path which,unsigned insertion,unsigned how)
{
    reset_case();
    lost=how&1u;swap=(how&2u)!=0;
    tick=UINT32_MAX-2011u;
    allow_narrow=true;simulate_busy=825;no_cache=false;
    if(which!=COLD)prime(which);
    if(which==COLD)simulate_busy=1498;
    unsigned resets=soft_count,off=off_count,starts=enabled,before=payload;
    began=activations;
    missing=insertion;
    inject=true;
    bool result=true;
    switch(which){
    case CARE: result=epd_present(fb,HOME|EPD_CLEAN|EPD_BASE_PASS);break;
    case PREDICT: result=epd_present(fb,HOME|EPD_BASE_PASS);break;
    case RETURN: result=epd_present(fb,(HOME&~EPD_PASSIVE)|EPD_BASE_PASS);break;
    case COLD: result=epd_present(fb,HOME|EPD_CLEAN);break;
    case WARM:
    case RETIRED: result=epd_present(fb,HOME);break;
    case PHOTO: result=epd_present(fb,PIC);break;
    case BASE: assert(epd_base_poll(tick,true,NULL));break;
    case DRAIN:
        while(epd_idle_sync(tick)!=UINT32_MAX){tick+=28;}
        break;
    case DROP: epd_service(tick,true);break;
    default: assert(0);
    }
    inject=false;
    assert(!cut);
    assert(!armed && !in_flight && (!power || !selected) && !luts);
    assert(!busy_bytes && !wrong_origin && !no_arm);
    assert(activations>=began && activations<=began+1);
    if(which==DROP || which==DRAIN)assert(activations==began);
    if(which==PHOTO && began!=activations)assert(mode==0xcf);
    if(!insertion){
        assert(result && !hit);
        if(which>=CARE){
            assert(power && active && mode==0xf7 && epd_last_full());
            assert(soft_count==resets+1 && init_mask==15 && off==off_count && starts==enabled);
            assert(payload-before==96000 && activations==began+1 && base_pending);
            tick+=12;
            assert(epd_base_poll(tick,true,NULL));
            assert(activations==began+2 && mode==0xff && payload-before==96000);
            assert(!memcmp(ram[1],glass,sizeof glass) && !memcmp(ram[0],glass,sizeof glass));
        }
        compare();
        return;
    }
    assert(hit && !power && !active);
    if(which>=CARE)assert(!result && !base_pending && !synced);
    if(which!=BASE && which!=DRAIN && which!=DROP && result){
        assert(activations==began+1);
        compare();
    }
    if(which==BASE)assert(base_disabled);
    /* No stale-cache reuse after any failed transfer. Do not try to
     * fetch a frame from the display, compare with the mock's observer. */
    tick+=25000;
    swap=!swap;
    fb[12]^=0x81;
    unsigned b=payload,n=activations;
    assert(epd_present(fb,HOME) && !epd_last_rapid());
    assert(activations==n+1 && payload==b+96000);
    compare();
    assert(!wrong_origin && !no_arm && !armed && !busy_bytes && !luts);
    assert(!cut);
}
static void cold_guards(void)
{
    uint32_t fast_ms=0;
    for(unsigned i=0;i<9;i++){
        reset_case();simulate_busy=825;
        prime(CARE);
        unsigned policy=HOME|EPD_BASE_PASS|EPD_CLEAN;
        switch(i){
        case 1: policy&=~EPD_PASSIVE;break; /* manual */
        case 2: policy&=~EPD_USB_CACHE;break;
        case 3: policy&=~EPD_BASE_PASS;break;
        case 4: tick+=6800;break;
        case 5: cache[112]^=1;break;
        case 6: epd_service(tick,true);break;
        case 7:
        case 8:
            assert(epd_present(fb,PIC) && repair.armed);
            tick+=250;
            if(i==8)assert(epd_idle_sync(tick)==28);
            memset(fb,0,sizeof fb);
            policy=(HOME&~EPD_PASSIVE)|EPD_BASE_PASS;
            break;
        }
        t0=tick;measure=true;
        unsigned n=enabled,b=payload;
        assert(epd_present(fb,policy) && epd_last_full() && mode==0xf7);
        measure=false;
        assert(payload-b==96000 && init_mask==15);
        assert(enabled==n+(i!=0));
        compare();
        if(!i)fast_ms=first_drive;
        else if(i==1){
            assert(first_drive>fast_ms);
            printf("PASS simulated setup waits, cold %u ms, powered %u ms\n",first_drive,fast_ms);
        }
    }
}
static void delayed_rise(void)
{
    const unsigned delays[]={21,52,120};
    for(unsigned i=0;i<sizeof delays/sizeof *delays;i++){
        reset_case();
        tick=UINT32_MAX-87u;
        simulate_busy=825;
        assertion_delay=delays[i];
        add_noise=true;noise_sent=false;
        unsigned before=activations;
        assert(!epd_present(fb,HOME|EPD_CLEAN));
        assert(activations==before+1 && !cut && !active && !power);
        assert(badge_due(tick,busy_release) && noise_sent && !synced);
        add_noise=false;assertion_delay=0;
        assert(epd_present(fb,HOME) && epd_last_full());
        compare();
    }
    /* A missing wire must fail closed within a bounded interval. */
    reset_case();
    tick=UINT32_MAX-80u;
    uint32_t start=tick;
    simulate_busy=0;skip_busy=true;
    assert(!epd_present(fb,HOME|EPD_CLEAN));
    assert(!power && !synced && !cut && tick-start<500u);
    skip_busy=false;
    /* Simulate a busy interval longer than the hard deadline. */
    simulate_busy=25000;
    assertion_delay=34;
    start=tick;
    assert(!epd_present(fb,HOME|EPD_CLEAN));
    assert(!power && !synced && blocked);
    assert(tick-start>=15000 && tick-start<15500);
    unsigned was=packets;
    assert(!epd_present(fb,HOME) && packets==was);
    tick=busy_release+1;assertion_delay=0;simulate_busy=825;
    assert(epd_present(fb,HOME) && epd_last_full());
    compare();
    cut=0;
    epd_service(tick,true);
}
/* A pair can straddle TX_LIMIT, or end part-way through an 8x8
 * tile. Build a per-bit reference independent of the packer. Both
 * planes must change inside the rectangle and nowhere else. */
static void mirror_edges(void)
{
    static uint8_t expected[480][100],packed[480][100];
    /* Exact byte counts near 1,600 and 1,920 and a full-screen fallback. */
    static const unsigned sizes[][2]={
        {1,1},{1,478},{4,480},{41,39},{100,16},{89,18},{19,101},
        {80,24},{17,113},{100,480},{5,400},{100,19},{96,20},{3,479}
    };
    reset_case();
    allow_narrow=true;no_cache=false;simulate_busy=823;
    assert(epd_present(fb,HOME|EPD_CLEAN));
    unsigned n=activations,p=packets,checks=0;
    assert(!command(0x44,NULL,4) && !command(0x32,fb,LUT_BYTES+1u));
    assert(!selected && !in_flight && packets==p);
    uint32_t mix=42;
    for(unsigned i=0;i<sizeof fb;i++){
        mix=1664525u*mix+1013904223u;
        fb[i]=(uint8_t)(mix>>24);
    }
    for(unsigned y=0;y<480;y++)for(unsigned x=0;x<800;x++){
        unsigned bit=(fb[(799u-x)*60u+(479u-y)/8u]>>y%8u)&1u;
        packed[y][x/8u]|=(uint8_t)(bit<<(7u-x%8u));
    }
    for(unsigned j=0;j<sizeof sizes/sizeof sizes[0];j++){
        unsigned w=sizes[j][0],h=sizes[j][1];
        for(unsigned k=0;k<10;k++){
            unsigned x=k%2?100u-w:0,y=k==9?480u-h:k%(481u-h);
            area_t a={8u*x,y,8u*w,h};
            memset(ram,0xa5,sizeof ram);
            memset(expected,0xa5,sizeof expected);
            for(unsigned row=y;row<y+h;row++)memcpy(expected[row]+x,packed[row]+x,w);
            delayed=(k&1u)!=0;
            unsigned sent_bytes=payload;
            assert(window(a,NULL) && mirror(fb,a));
            assert(payload-sent_bytes==2u*w*h && !selected && !in_flight);
            assert(!memcmp(expected,ram[0],sizeof expected));
            assert(!memcmp(expected,ram[1],sizeof expected));
            assert(n==activations && !busy_bytes);
            checks++;
        }
    }
    delayed=false;
    epd_service(tick,true);
    assert(!power && !in_flight);
    printf("PASS %u native mirror rectangles against per-bit reference, delayed IRQs and exact boundaries\n",checks);
}
int main(void)
{
    unsigned runs=0;
    for(enum path which=COLD;which<END;which++){
        trial(which,0,0);
        unsigned slots=slot;
        assert(slots>0);
        for(unsigned q=0;q<4;q++)for(unsigned j=1;j<=slots;j++){
            trial(which,j,q);
            runs++;
        }
        printf("PASS %-9s %u SPI calls x 4\n",label[which],slots);
    }
    cold_guards();delayed_rise();mirror_edges();
    printf("PASS %u SPI failures, delayed BUSY, stuck line, glitches, wrap, next-frame recovery\n",runs);
    return 0;
}
