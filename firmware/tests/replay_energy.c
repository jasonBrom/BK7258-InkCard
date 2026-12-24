/* Feed timed frames from the paired air test into the complete EPD
 * command path. BUSY durations are controlled inputs, not measurements. */
#define main stock_display_test
#include "test_display.c"
#undef main
#include "ink_change.h"
#include <stdlib.h>

static unsigned hexchar(void)
{
    int c=getchar();
    assert((c>='0' && c<='9') || (c>='a' && c<='f'));
    return c<='9'?(unsigned)(c-'0'):(unsigned)(c-'a'+10);
}
static void apply_changes(void)
{
    int ch;
    while((ch=getchar())!='\n'){
        if(ch=='\r'){assert(getchar()=='\n');break;}
        assert(ch!=EOF && ungetc(ch,stdin)==ch);
        unsigned p=0;
        for(unsigned i=0;i<4;i++)p=p*16u+hexchar();
        assert(p<sizeof fb);
        unsigned b=hexchar();
        fb[p]=(uint8_t)(b*16u+hexchar());
    }
}
int main(void)
{
    unsigned start=UINT32_MAX-7200000u,last=0,count=0,clean=0,skips=0;
    tick=start;allow_narrow=true;no_cache=false;
    memset(fb,0,sizeof fb);
    unsigned at,crc;
    while(scanf("%u %u",&at,&crc)==2){
        assert(getchar()==' ');
        apply_changes();
        assert(crc==badge_crc32(fb,sizeof fb));
        assert(at<86400000u && (!count || at>last));
        last=at;
        if(badge_due(start+at,tick))tick=start+at;
        tick+=epd_air_wait(tick);
        epd_service(tick,false);
        swap=(count*5%43)<20;delayed=(count*77%29)<11;
        unsigned prev=activations;
        bool care=!count || epd_air_care(tick);
        unsigned flags=EPD_SENSOR|EPD_BASE_PASS|(care?EPD_CLEAN:0)|(count?EPD_PASSIVE:0);
        simulate_busy=care?1499:824;
        assert(epd_present(fb,flags) && !epd_last_rapid());
        compare();
        if(epd_last_full()){
            clean++;
            tick+=12;simulate_busy=824;
            assert(epd_base_poll(tick,true,NULL) && activations==prev+2);
            compare();
        }
        if(activations==prev)skips++;
        assert(!power && !busy_bytes && !armed && !no_arm && !wrong_origin && !luts);
        count++;
    }
    unsigned sent,n;
    assert(scanf("end %u",&sent)==1 && sent==count && count);
    uint64_t drive=epd_drive_ms(&n);
    assert(n==activations && activations==count-skips+clean);
    printf("%u %u %u %u %u %llu\n",count,skips,clean,activations,payload,(unsigned long long)drive);
    return 0;
}
