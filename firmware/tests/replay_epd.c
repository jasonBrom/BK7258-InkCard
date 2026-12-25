/* Host only. Native display mock, no serial port. */
#define board_output fixture_output
#define bk_spi_write_bytes_async fixture_spi
#define main stock_display_suite
#include "test_display.c"
#undef main
#undef board_output
#undef bk_spi_write_bytes_async
#include "ui_fixtures.h"
#include "ink_change.h"
/* Keep power events separate from the 4.0.7 framebuffer trace. */
static unsigned enables,soft_restarts;
static bool first_reset;
void board_output(unsigned pin,bool high)
{
    if(pin==PIN_EPD_EN && high && !power){
        enables++;
        first_reset=true;
    }
    fixture_output(pin,high);
}
int bk_spi_write_bytes_async(spi_id_t id,const void *p,uint32_t n)
{
    if(!dc && n==1 && *(const uint8_t *)p==0x12){
        assert(power);
        if(!first_reset)soft_restarts++;
        first_reset=false;
    }
    return fixture_spi(id,p,n);
}
static model_t m;
static unsigned rand_state;
static unsigned step(void)
{
    rand_state=rand_state*1664525u+1013904223u;
    return rand_state>>10;
}
static int triangle(unsigned i, unsigned n)
{
    unsigned t=i%(2*n);
    return t<n?(int)t:(int)(2*n-t);
}
static void screen_data(unsigned i,bool usb)
{
    env_report_t *a=&m.air;
    unsigned r=step();
    m.now=10000+i*6000;
    if(i && i%41<2)return; /* deliberately unchanged targets */
    m.mv=usb?4140+(i/180)%5*10:3930-(i/144)*2;
    a->serial=i+1;a->published=m.now-57;
    /* A drifting desk, then sharp crossings of every grade boundary.
     * Fixed integer stimuli with no user data and no random time seed. */
    unsigned c=i%900;
    int q=c<820? 440+triangle(c,163)*8+(int)(r%26) :
        ((int[]){500,510,1000,1010,1510,1380,2000,2010,2500,2510,3500,3510})[(c-820)/3%12];
    a->q.iaq10=a->index10=q;
    a->q.eco2_ppm=400+q*3/4+(i%5);
    a->q.tvoc_ppb=a->ppb=31+q/3;
    a->env=(reading_t){.valid=true,.gas=GAS_VALID,.temp_centi=1940+triangle(i/3,327),
        .rh_centi=3890+triangle(i/2,1380)+(int)((r>>8)%30),.pressure_pa=101402+triangle(i/4,712),
        .gas_ohm=126800-q*28+(r%408)};
    m.env=a->env;
    ui_render(fb,&m);
}
int main(int argc,char**argv)
{
    bool moving=argc==3 && !strcmp(argv[2],"--home-shift");
    assert((argc==2 || moving) && (!strcmp(argv[1],"0") || !strcmp(argv[1],"1")));
    static uint8_t original[BADGE_FB_SIZE];
    unsigned moves=0;
    /* Compare the same input sequence even when the fixture deliberately
     * reuses a previous drawing for two consecutive requests. */
    unsigned previous_offset=0;
    uint32_t last_move=0;
    bool usb=atoi(argv[1])==1;
    const unsigned runs=14401u;
    rand_state=47491;
    memset(&m,0,sizeof m);m.page=ENV_PAGE;m.view=ROOT;
    m.status=usb?1:0;
    m.air.q=(air_result_t){.enabled=true,.valid=true,.tvoc=true,.stabilized=true,
        .run_in=true,.eco2=true,.accuracy=3,.tvoc_accuracy=2,.eco2_accuracy=3};
    m.air.odor.state=ODOR_BACKGROUND;
    m.air.climate=CLIMATE_OK;
    app_media(&m);
    allow_narrow=true;no_cache=false;
    unsigned start=UINT32_MAX-7177253u,prev_care=start,stamp=0,formerly=0;
    unsigned changed=0;
    puts("i,hash,full,base,duplicate,scheduled,prior_full,cold,pre_bytes,post_bytes,bytes,activations,origin,armed,narrow,clock");
    tick=start;
    for(unsigned i=0; i<runs; i++){
        if(moving)memcpy(fb,original,sizeof fb);
        screen_data(i,usb);
        if(moving)memcpy(original,fb,sizeof fb);
        uint32_t scheduled=start+i*6000u;
        if(badge_due(scheduled,tick))tick=scheduled;
        tick+=epd_air_wait(tick);
        epd_service(tick,false);
        swap=(i*5%43)<20;delayed=(i*77%29)<11;
        unsigned prev=activations,bytes=payload,pre=sent_before,post=sent_after;
        unsigned bad=wrong_origin,not_armed=no_arm,narrow=narrow_triggers;
        bool cold=!power;
        unsigned iscare=i && epd_air_care(tick);
        unsigned options=EPD_SENSOR|EPD_BASE_PASS;
        if(!i||iscare)options|=EPD_CLEAN;
        if(i){
            options|=EPD_PASSIVE;
            if(usb)options|=EPD_BURST|EPD_USB_CACHE;
        }
        unsigned call_at=tick;
        simulate_busy=(!i||iscare)?1499:824;
        unsigned crc=badge_crc32(fb,sizeof fb);
        if(moving){
            assert(epd_present_poll(fb,options|EPD_DWELL,NULL));
            unsigned offset=0;
            /* Anchor: first non-white dot on the unchanged top header. */
            for(;offset<100*480u;offset++)if(!(fb[offset/8]&(128u>>(offset%8))))break;
            assert(offset<100*480u);
            if(!i || offset!=previous_offset){
                if(i){
                    assert(epd_last_full() && call_at-last_move>=1800000u);
                    moves++;
                }
                previous_offset=offset;
                last_move=call_at;
            }
        }else assert(epd_present(fb,options));
        assert(!epd_last_rapid());
        bool full=epd_last_full();
        bool driven=activations>prev;
        if(i && crc!=stamp)changed++;
        if(!driven)assert(stamp==crc && i);
        stamp=crc;
        compare();
        if(full){
            if(i)assert((uint32_t)(call_at-prev_care)>=300000u);
            prev_care=tick;
            tick+=12;simulate_busy=824;
            unsigned prior=payload;
            assert(epd_base_poll(tick,true,NULL));
            assert(activations-prev==2 && prior==payload);
            compare();
        }else assert(activations-prev<=1);
        assert(driven||bytes==payload);
        assert(!busy_bytes&&!luts&&!armed);
        assert(!no_arm&&!wrong_origin);
        if(!usb)assert(!power);
        printf("%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
          i,crc,full,full,!driven,iscare,formerly,cold,sent_before-pre,
          sent_after-post,payload-bytes,activations-prev,wrong_origin-bad,no_arm-not_armed,
          narrow_triggers-narrow,bus_hz);
        if(driven)formerly=full;
        if(i%1200==1199)fflush(stdout);
    }
    epd_service(tick,true);
    assert(!power && !armed && !busy_bytes);
    if(!usb)assert(!soft_restarts);
    if(moving){
        assert(moves>0 && moves<=48);
        fprintf(stderr,"existing maintenance shifts=%u\n",moves);
    }
    fprintf(stderr,"supply=%s frames=%u changed=%u activations=%u power_ups=%u soft_restarts=%u\n",
            usb?"USB":"battery",runs,changed,activations,enables,soft_restarts);
}
