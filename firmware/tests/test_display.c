#include "board_io.h"
#include <os/os.h>
#include <driver/spi.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned tick,credit,activations,packets,partial_windows,payload,luts,analog_stops;
static bool swap,armed;
static unsigned sent_before,sent_after;
static bool last_conditioned;
static unsigned pulse_seen,busy_release,simulate_busy,last_units;
static bool delayed,lose_data_irq;
static const uint8_t *in_flight;
static uint8_t pending_bytes[1600];
static unsigned pending_len,late_packets;
static spi_id_t pending_id;
static bool power,stuck,missing_tx,skip_busy,active,dc,selected,driving,fail_area;
static uint8_t cmd,mode,ram[2][480][100],glass[480][100];
static unsigned x0,x1,y0,y1,cursor;
static unsigned narrow_triggers,fail_after_activation;
/* The address window does not move either RAM counter. Track both even
 * for a refresh with no ensuing write, and count traffic during BUSY
 * independently of what the GPIO sampler reports. */
static unsigned ram_x,ram_y,ready_axes,wrong_origin,no_arm;
/* Snapshot the activation range before mirror writes re-park RAM. */
static unsigned act_x0,act_x1,act_y0,act_y1;
static unsigned busy_bytes,noise_tick,assertion_delay;
static bool add_noise,noise_sent;
static unsigned bus_hz;
static bool allow_narrow;
static void (*done)(spi_id_t,void*);
unsigned rtos_get_time(void){return tick;}
void rtos_delay_milliseconds(unsigned ms){tick+=ms;}
int rtos_init_semaphore(beken_semaphore_t *s,unsigned n){(void)n;*s=&credit;return 0;}
int rtos_get_semaphore(beken_semaphore_t *s,unsigned ms)
{
    (void)s;
    if(in_flight){
        assert(selected && ms && !credit && active);
        assert(!memcmp(in_flight,pending_bytes,pending_len));
        in_flight=NULL;late_packets++;
        if(!lose_data_irq || !dc || (cmd!=0x24 && cmd!=0x26))done(pending_id,NULL);
    }
    if(credit){credit=0;return 0;}
    tick+=ms;return -1;
}
int rtos_set_semaphore(beken_semaphore_t *s){(void)s;credit=1;return 0;}
void board_output(unsigned pin,bool high)
{
    assert(!in_flight);
    if(pin==PIN_EPD_EN){
        power=high;
        if(high){
            memset(ram,0xa5,sizeof ram);driving=false;armed=false;
            ram_x=ram_y=0xffffu;ready_axes=0;
        }
    }
    if(pin==PIN_EPD_DC)dc=high;
    if(pin==PIN_EPD_CS)selected=!high;
}
void board_input(unsigned pin){(void)pin;}
bool board_level(unsigned pin){
    assert(pin==PIN_EPD_BUSY);
    if(stuck)return true;
    if(driving && simulate_busy && !badge_due(tick,busy_release-simulate_busy+assertion_delay))
        return false;
    if(driving && simulate_busy && !badge_due(tick,busy_release)){
        if(add_noise && !noise_sent && badge_due(tick,busy_release-17u)){
            noise_sent=true;noise_tick=tick;
        }
        return !(add_noise && noise_sent && tick==noise_tick);
    }
    if(driving){driving=false;return !simulate_busy && !skip_busy;}
    return false;
}
int gpio_dev_map(unsigned pin,unsigned fn){(void)pin;(void)fn;return 0;}
int bk_spi_driver_init(void){return 0;}
int bk_spi_init(spi_id_t id,const spi_config_t *c)
{(void)id;bus_hz=c->baud_rate;assert(power && (bus_hz==13000000 || bus_hz==6500000));active=true;return 0;}
int bk_spi_deinit(spi_id_t id){(void)id;assert(active);active=false;return 0;}
int bk_spi_register_tx_finish_isr(spi_id_t id,void(*cb)(spi_id_t,void*),void *p)
{(void)id;(void)p;done=cb;return 0;}
int bk_spi_unregister_tx_finish_isr(spi_id_t id){(void)id;done=NULL;return 0;}
static unsigned u16(const uint8_t *p){return p[0]+256u*p[1];}
#ifndef ORIGINAL_POLICY
/* Independent actuation oracle in native panel coordinates. One byte per
 * pixel is intentional. No sharing of bit-plane math with the firmware. */
static uint8_t left_steps[480][100][8],active_mask[480][100];
static int8_t net_steps[480][100][8];
static unsigned last_phases;
static uint64_t matched_steps,held_steps,reverse_steps;
static void check_electrical_planes(void)
{
    unsigned n=(mode!=0xcc && mode!=0x0c)?0u:
        last_units==4?4u:last_units==5?3u:last_units==8?2u:0u;
    if(!n){
        last_phases=0;
        if(mode!=0xf7)assert(!memcmp(ram[1],glass,sizeof glass));
        else assert(!memcmp(ram[1],ram[0],sizeof glass));
        return;
    }
    assert(!last_phases || n==last_phases);
    if(!last_phases){
        memset(active_mask,0,sizeof active_mask);
        memset(net_steps,0,sizeof net_steps);
        memset(left_steps,0,sizeof left_steps);
    }
    for(unsigned y=0;y<480;y++)for(unsigned x=0;x<100;x++){
        uint8_t old=glass[y][x], a=ram[1][y][x], b=ram[0][y][x];
        if(!active_mask[y][x] && old==b && old==a)continue;
        unsigned next=0;
        for(unsigned j=0;j<8;j++){
            unsigned bit=1u<<j;
            bool flipped=!!((old^b)&bit);
            unsigned left=flipped?n:left_steps[y][x][j];
            assert(!!left==!!((a^b)&bit));
            if(left){
                int v=net_steps[y][x][j];
                if(b&bit){assert(!(a&bit));v++;}
                else{assert(a&bit);v--;}
                assert(v>=-(int)n && v<=(int)n);
                net_steps[y][x][j]=(int8_t)v;
                --left;
                if(v==-(int)n || v==(int)n)left=0;
                if(!flipped)held_steps++;
                if(flipped && (active_mask[y][x]&bit))reverse_steps++;
                matched_steps++;
            }
            if(left)next|=bit;
            left_steps[y][x][j]=(uint8_t)left;
        }
        active_mask[y][x]=(uint8_t)next;
    }
    last_phases=n;
}
#endif
int bk_spi_write_bytes_async(spi_id_t id,const void *v,uint32_t n)
{
    const uint8_t *d=v;
    assert(power && selected && active);packets++;
    if(stuck || (driving && simulate_busy && !badge_due(tick,busy_release)))busy_bytes+=n;
    if(!dc){
        assert(n==1);cmd=d[0];
        if(cmd==0x20){
            if(mode==0x03){assert(armed);analog_stops++;armed=false;}
            else if(mode!=0xb9){
                assert(mode==0xf7 || mode==0xff || mode==0xcf || mode==0xcc || mode==0x0c);
                if(mode==0xcc || mode==0x0c){assert(armed && luts);}
                if(mode==0xff || mode==0xf7 || mode==0xcf){
                    act_x0=x0;act_x1=x1;act_y0=y0;act_y1=y1;
                    if(ram_x!=x0 || ram_y!=y0)wrong_origin++;
                    if(ready_axes!=3u)no_arm++;
                }
                ready_axes=0;
                if(x0 || x1!=799 || y0 || y1!=479){
                    assert(allow_narrow && mode==0xff);
                    ++narrow_triggers;
                    /* Even controllers ignoring a RAM rectangle must see
                     * identical data outside every proposed window. */
                    for(unsigned y=0;y<480;y++)for(unsigned x=0;x<100;x++)
                        if(x<x0/8 || x>x1/8 || y<y0 || y>y1)
                            assert(glass[y][x]==ram[0][y][x] && ram[0][y][x]==ram[1][y][x]);
                }
#ifdef ORIGINAL_POLICY
                if(mode!=0xf7)assert(!memcmp(ram[1],glass,sizeof glass));
                else assert(!memcmp(ram[1],ram[0],sizeof glass));
#else
                check_electrical_planes();
#endif
                memcpy(glass,ram[0],sizeof glass);
                if(swap){
                    memcpy(ram[0],ram[1],sizeof glass);memcpy(ram[1],glass,sizeof glass);
                }
                activations++;driving=true;busy_release=tick+simulate_busy;
            }
        }
        assert(cmd!=0x03 && cmd!=0x04 && cmd!=0x2c && cmd!=0x36 && cmd!=0x1a);
    }else if(cmd==0x10){
#ifdef ORIGINAL_POLICY
        assert(n==1 && d[0]==1 && !armed);
#else
        assert(n==1 && d[0]==3 && !armed);
#endif
    }else if(cmd==0x32){
        assert(n==105 && !d[0] && !d[30] && !d[40]);
        last_conditioned=false;
#ifdef ORIGINAL_POLICY
        assert(d[10]==0x80 && d[20]==0x40);
        assert((d[50]==9 || d[50]==5 || d[50]==3 || d[50]==2 || d[50]==1 || d[50]==16) && d[51]==1);
#else
        if(d[10]==0x98){
            assert(d[20]==0x64 && d[50]==2 && d[51]==2 && d[52]==16 && d[53]==1);
            int sum=0;
            for(unsigned i=0;i<4;i++){
                unsigned sel=(d[10]>>(6-2*i))&3u,rev=(d[20]>>(6-2*i))&3u;
                assert(i==3?(!sel && !rev):(sel+rev==3 && sel && rev));
                sum+=sel==2?d[50+i]:sel==1?-d[50+i]:0;
            }
            assert(sum==16);last_conditioned=true;
        }else{
            assert(d[10]==0x80 && d[20]==0x40);
            assert((d[50]==4 || d[50]==5 || d[50]==8 || d[50]==9 || d[50]==10 || d[50]==12 || d[50]==14 || d[50]==16) && d[51]==1);
        }
        for(unsigned first=0;first<100;first++)
            if(first!=10 && first!=20 && first!=50 && first!=51 &&
               !(last_conditioned && (first==52 || first==53)))assert(!d[first]);
        for(unsigned j=100;j<105;j++)assert(d[j]==0x86);
#endif
        last_units=last_conditioned?d[52]:d[50];
        ++luts;armed=true;pulse_seen|=1u<<last_units;
    }else if(cmd==0x44){
        ready_axes=0;assert(n==4);x0=u16(d);x1=u16(d+2);assert(x0%8==0 && x1%8==7 && x0<=x1 && x1<800);
    }else if(cmd==0x45){
        ready_axes=0;assert(n==4);y0=u16(d);y1=u16(d+2);assert(y0<=y1 && y1<480);
    }else if(cmd==0x4e){assert(n==2 && u16(d)==x0);ram_x=x0;ready_axes|=1u;}
    else if(cmd==0x4f){assert(n==2 && u16(d)==y0);ram_y=y0;ready_axes|=2u;cursor=y0;}
    else if(cmd==0x22){assert(n==1);mode=d[0];}
    else if(cmd==0x24 || cmd==0x26){
        if(fail_after_activation && activations==fail_after_activation)return -1;
        if(cmd==0x26)sent_before+=n;else sent_after+=n;
        unsigned pitch=(x1-x0+1)/8;payload+=n;assert(n && n<=1600 && !(n%pitch) && cursor+n/pitch<=y1+1);
        if(pitch!=100 || y0 || y1!=479){
            if(fail_area)return -1;
            if(cursor==y0)partial_windows++;
        }
        for(unsigned i=0;i<n;i+=pitch)memcpy(&ram[cmd==0x26][cursor++][x0/8],d+i,pitch);
        ram_y=cursor==y1+1?y0:cursor;
        ready_axes=0;
    }
    assert(!in_flight && !credit && n<=sizeof pending_bytes);
    if(delayed){
        in_flight=v;pending_id=id;pending_len=n;
        memcpy(pending_bytes,v,n);
    }else if(!missing_tx)done(id,NULL);
    return 0;
}
static uint8_t fb[BADGE_FB_SIZE],cache[BADGE_FB_SIZE];
static bool no_cache=true;
#ifndef ORIGINAL_POLICY
#include "ink_phase.h"
static ink_phase_t progress_store;
static bool phase_denied;
#endif
void *psram_malloc(size_t bytes){
#ifndef ORIGINAL_POLICY
    if(bytes==sizeof progress_store)return phase_denied?NULL:&progress_store;
#endif
    assert(bytes==sizeof cache);return no_cache?NULL:cache;
}
static void compare(void);
static void check(unsigned expected)
{
    unsigned prev=activations;
    assert(epd_update(fb) && !power && !active && cmd==0x10);
    assert(activations==prev+1 && mode==expected);
    compare();
}
static void compare(void){
    for(unsigned y=0;y<480;y++)for(unsigned x=0;x<800;x++){
        bool b=(fb[(799-x)*60+(479-y)/8]>>(7-(479-y)%8))&1;
        assert(((glass[y][x/8]>>(7-x%8))&1)==b);
    }
}
#ifndef ORIGINAL_POLICY
/* Change the RAM exchange decision between successive activations,
 * including full-sized deltas, both edges of the playfield and the
 * 144 px seam. Switching between overlapping bands must not leave
 * stale pixels in either address space. */
static unsigned hook_visits,drive_visits;
static void poll_watch(uint32_t now,bool scan){
    assert(now==tick && power && !selected);hook_visits++;
    if(scan){assert(driving);drive_visits++;}
}
static void poll_check(void)
{
    tick=UINT32_MAX-110;
    simulate_busy=940;hook_visits=0;
    assert(epd_present_poll(fb,EPD_BURST|EPD_CLEAN,poll_watch));
    assert(hook_visits>290 && hook_visits<325 && hook_visits==drive_visits);
    drive_visits=0;
    hook_visits=0;fb[37]^=1;simulate_busy=128;
    assert(epd_present(fb,EPD_BURST) && !hook_visits);
    fb[389]^=1;
    assert(epd_present_poll(fb,EPD_BURST|EPD_RAPID,poll_watch) && !hook_visits);
    assert(epd_service(tick,true)==UINT32_MAX);check(0xf7);
    stuck=true;fb[120]^=1;
    assert(!epd_present_poll(fb,EPD_BURST,poll_watch) && hook_visits);
    assert(!drive_visits);stuck=false;hook_visits=0;check(0xf7);
    assert(!hook_visits);simulate_busy=0;
    puts("PASS scoped EPD idle hook, clock wrap, experimental exclusion, release on timeout");
}
static void asymmetric(void)
{
    uint32_t seed=0xeb60d163u;
    const unsigned f=EPD_BURST;
    assert(epd_present(fb,f|EPD_CLEAN));
    for(unsigned i=0;i<512;i++){
        unsigned n=activations;
        sent_before=sent_after=0;
        swap=(seed>>23)&1u;
        bool sprite=i%23>=12;
        unsigned policy=sprite?(EPD_BURST|EPD_PLAY|EPD_RAPID):f;
        if(sprite && i%23!=12)policy|=EPD_SPRITES;
        if(i%23==4)for(unsigned j=0;j<sizeof fb;j++)fb[j]^=0xaa;
        else if(i%23==10)memset(fb,0xff,sizeof fb);
        else{
            unsigned changes=1+seed%53;
            for(unsigned j=0;j<changes;j++){
                seed=seed*1664525u+1013904223u;
                unsigned row=sprite?376u+(seed>>11)%173u:(seed>>12)%800u;
                unsigned x=(seed>>3)%60u;
                if((j&3)==0){row=(seed&128)?376:548;x=(seed&16)?17:18;}
                fb[row*60+x]^=1u<<((seed>>26)&7u);
            }
        }
        assert(epd_present(fb,policy));
        assert(sent_before<=sent_after && sent_after<=48000u);
        if(!i)assert(sent_before==0 && sent_after>0);
        assert(activations==n || activations==n+1);
        compare();
        sent_before=sent_after=0;
        assert(epd_present(fb,policy) && !sent_before && !sent_after);
        tick+=16;
    }
    assert(epd_service(tick,true)==UINT32_MAX && !power && !active);
    puts("PASS prior-plane clipping across 512 mixed updates, alternate RAM swaps, seam and unchanged repeats");
}
#endif
int main(void){
    memset(fb,255,sizeof(fb));
    badge_pixel(fb,0,799,true);badge_pixel(fb,0,0,true);badge_pixel(fb,0,1,true);
    badge_pixel(fb,479,799,true);badge_pixel(fb,479,798,true);badge_pixel(fb,479,0,true);
    badge_pixel(fb,8,17,true);badge_pixel(fb,7,18,true);
    stuck=true;assert(!epd_update(fb) && tick>=15000 && !power && !active);
    stuck=false;missing_tx=true;assert(!epd_update(fb) && !power && !active);
    missing_tx=false;check(0xf7);check(0xf7); /* low-memory fallback */
    no_cache=false;check(0xf7);cache[442]^=0x40;check(0xf7); /* lost retention */
    unsigned sent=packets;
    assert(epd_update(fb) && packets==sent && !power);
    badge_pixel(fb,0,799,false);badge_pixel(fb,21,81,true);badge_pixel(fb,479,0,false);
    check(0xff);assert(!partial_windows); /* Cold differential seeds two complete planes. */
    for(int i=0;i<20;i++){fb[i+73]^=0x21;check(0xff);}
    for(int i=0;i<18;i++){memset(fb,i*37,sizeof fb);check(0xff);}
    skip_busy=true;fb[7]^=0x80;assert(!epd_update(fb) && !power);
    skip_busy=false;check(0xf7);
    for(int i=0;i<14;i++)fb[i*52*60+i]^=255;
    check(0xff);
    for(unsigned pass=0;pass<2;pass++){
        swap=pass!=0;
        fb[100]^=1;
        assert(epd_present(fb,EPD_BURST) && power && mode==0xff);
        fb[4000]^=1;
        payload=0;assert(epd_present(fb,EPD_BURST) && mode==0xcf && payload==18);
        compare();
        fb[2345]^=0xff;
        fail_area=true;assert(!epd_present(fb,EPD_BURST) && !power && !active);
        fail_area=false;check(0xf7);
        tick=UINT32_MAX-120;
        for(unsigned i=0;i<70;i++){
            unsigned policy=EPD_BURST|EPD_PLAY|EPD_RAPID|(((i/10)%5u)<<EPD_GEAR_SHIFT);
            unsigned ind=(i*613u+77u)%BADGE_FB_SIZE;
            if(i%4){ind=376*60+ind%(173*60);policy|=EPD_SPRITES;}
            fb[ind]^=(uint8_t)(i+1);
            payload=0;
            assert(epd_present(fb,policy));
            assert(power && mode==(i?0x0c:0xcc));
            assert(i?payload<800:payload==96000);
            assert(epd_service(tick,false)<=180);
            compare();
            tick+=18;
            unsigned n=packets;assert(epd_present(fb,policy) && n==packets);
        }
#ifndef ORIGINAL_POLICY
        /* Low-level game/text LUT switching remains valid even though the
         * new application requests a stock repaint across pause/resume. */
        unsigned before_luts=luts, before_stops=analog_stops;
        for(unsigned j=0;j<6;j++){
            bool moving=(j&1u)!=0;
            unsigned policy=EPD_BURST|EPD_RAPID|(moving?EPD_PLAY|EPD_SPRITES:EPD_STREAM);
            fb[5480+j]^=8; /* Deliberately outside the sprite band. */
            payload=0;
            assert(epd_present(fb,policy) && mode==0x0c && epd_last_rapid());
            assert(analog_stops==before_stops && luts==before_luts+j+1 && payload<1800);
            compare();tick+=20;
        }
#endif
        assert(epd_service(tick+200,false)==UINT32_MAX && !active && !power);
        assert(analog_stops==2*pass+1);
        check(0xf7); /* Explicit restoration on leaving experimental mode */
        for(unsigned i=0;i<32;i++){
            for(unsigned j=0;j<40+(i%3)*150;j++)
                fb[(i*4327u+j*(i%2?487u:1u))%BADGE_FB_SIZE]^=(uint8_t)(1+j);
            assert(epd_present(fb,EPD_BURST) && power);
            assert(mode==(i?0xcf:0xff));
            compare();
        }
        assert(epd_present(fb,EPD_CLEAN) && !power && mode==0xf7);
        for(unsigned i=0;i<4;i++){
            fb[1097*i]^=0x19;
            assert(epd_present(fb,EPD_BURST|EPD_RAPID) && mode==(i?0x0c:0xcc));
            compare();
        }
        #ifdef ORIGINAL_POLICY
        assert(pulse_seen==((1u<<1)|(1u<<2)|(1u<<3)|(1u<<5)|(1u<<9)|(1u<<16)));
#else
        assert(pulse_seen==((1u<<9)|(1u<<10)|(1u<<12)|(1u<<14)|(1u<<16)));
#endif
        assert(epd_service(tick,true)==UINT32_MAX && !active && !power);
        check(0xf7);
    }
    tick=UINT32_MAX-150u;
    fb[5480]^=0x19;
    assert(epd_present(fb,EPD_BURST|EPD_RAPID) && armed && power);
    tick+=245u;
    assert(epd_service(tick,false)>1500 && power && !armed);
    payload=0;fb[5535]^=3;tick+=340;
    assert(epd_present(fb,EPD_BURST|EPD_RAPID) && mode==0xcc && payload<1500);
    compare();
    unsigned n_lut=luts;
    for(int i=0;i<12;i++){
        payload=0;fb[12000+i*17]^=0x81;
        assert(epd_present(fb,EPD_BURST|EPD_RAPID|EPD_STREAM) && power && armed);
        compare();assert(payload<1800 && luts==n_lut+1);
        tick+=72;
    }
#ifndef ORIGINAL_POLICY
    assert(epd_last_rapid());
    assert(epd_present(fb,EPD_BURST|EPD_RAPID|EPD_LIGHT) && !epd_last_rapid() && luts==n_lut+1);
    pulse_seen=0;
    for(unsigned k=0;k<4;k++){
        fb[1549+k]^=0x89;
        assert(epd_present(fb,EPD_BURST|EPD_RAPID|EPD_LIGHT) && epd_last_rapid() && luts==n_lut+2);
        compare();assert(pulse_seen==(1u<<9));
    }
    n_lut++;
#endif
    fb[12404]^=0x55;
    assert(epd_present(fb,EPD_BURST|EPD_RAPID)&&luts==n_lut+2);
    compare();tick+=2500;
    assert(epd_service(tick,false)==UINT32_MAX && !power);
    check(0xf7);
    delayed=true;lose_data_irq=true;
    fb[111]^=4;
    unsigned before=activations;
    assert(!epd_present(fb,EPD_BURST) && !in_flight && !power && activations==before);
    lose_data_irq=false;check(0xf7);
    for(unsigned i=0;i<12;i++){
        /* Fifty sparse groups defeat a fixed window list. */
        for(unsigned j=0;j<50;j++)fb[j*960+((j+i)%2?53:2)]^=(uint8_t)(1+i*3);
        payload=0;
        assert(epd_present(fb,EPD_BURST) && !in_flight && !credit);
        assert(!i || (payload>0 && payload<=96000));
        compare();
    }
    assert(epd_service(tick,true)==UINT32_MAX && late_packets>250);
    tick=UINT32_MAX-25000u;
    for(unsigned i=0;i<14;i++){
        fb[116]^=32;payload=0;
        assert(epd_present(fb,EPD_BURST|EPD_USB_CACHE));
        assert(!armed && power && mode==(i==0 || i==8 ? 0xff : 0xcf));
        if(i)assert(payload==2);
        compare();
        tick+=6000;
        assert(epd_service(tick,false)>0 && power && active);
    }
    assert(epd_service(tick+1000,false)==UINT32_MAX && !power && !active);
#ifndef ORIGINAL_POLICY
    asymmetric();
    poll_check();
    unsigned menu=EPD_BURST|EPD_RAPID|EPD_STREAM|EPD_USB_CACHE;
    tick=UINT32_MAX-3500;
    fb[100]^=128;assert(epd_present(fb,menu));compare();
    assert(armed && power && epd_service(tick,false)==180);
    tick+=180;assert(epd_service(tick,false)>6400 && !armed && power);
    tick+=5850;fb[100]^=8;payload=0;
    assert(epd_present(fb,menu));compare();
    /* Gate positions 0 (prior) and 4 (current), across two planes. */
    assert(armed && power && payload==10 && epd_last_rapid());
    tick+=201;assert(epd_service(tick,false)>6000 && power && !armed);
    tick+=6650;assert(epd_service(tick,false)==UINT32_MAX && !power && !armed);
    check(0xf7);
    puts("PASS separate 6.8 s USB rapid digital cache from the 180 ms analog cutoff");
    unsigned read=EPD_BURST|EPD_USB_CACHE|EPD_USB_READ;
    tick=UINT32_MAX-25000u;
    fb[262]^=0xa5;assert(epd_present(fb,read));compare();
    assert(!armed && power && epd_service(tick,false)==45000);
    for(unsigned i=0;i<4;i++){
        tick+=30000;
        assert(epd_service(tick,false)==15000 && !armed && power);
        payload=0;fb[265]^=0x81;assert(epd_present(fb,read));
        assert(!armed && payload<256);
        compare();
    }
    tick+=45000;assert(epd_service(tick,false)==UINT32_MAX && !power);
    fb[277]^=8;assert(epd_present(fb,read|EPD_RAPID|EPD_STREAM));
    assert(power && armed && epd_service(tick,false)==180);
    tick+=181;assert(epd_service(tick,false)>44000 && power && !armed);
    tick+=34000;payload=0;fb[277]^=1;
    assert(epd_present(fb,read|EPD_RAPID|EPD_STREAM));
    assert(payload<256 && armed && power);
    compare();assert(epd_service(tick,true)==UINT32_MAX && !power && !armed);
    check(0xf7);
    puts("PASS reader digital RAM up to 45 s on USB, no relaxed analog limit, rollover, unplug cutoff");
    unsigned wifi_read=EPD_BURST|EPD_AWAKE_READ,wifi_chat=EPD_BURST|EPD_AWAKE_CHAT;
    tick=UINT32_MAX-20000u;
    fb[108]^=32;assert(epd_present(fb,wifi_read));compare();
    assert(!armed && power && epd_before_wait(tick,true)==30000);
    tick+=25500;assert(epd_before_wait(tick,true)==4500 && power && !armed);
    payload=0;fb[111]^=4;assert(epd_present(fb,wifi_read));
    assert(!armed && payload<256);compare();
    assert(epd_before_wait(tick,false)==UINT32_MAX && !power);
    fb[156]^=8;assert(epd_present(fb,wifi_chat|EPD_RAPID|EPD_STREAM));
    assert(power && armed && epd_before_wait(tick,true)==180);
    tick+=181;assert(epd_before_wait(tick,true)>6400 && !armed && power);
    tick+=5000;payload=0;fb[156]^=1;
    assert(epd_present(fb,wifi_chat|EPD_RAPID|EPD_STREAM));
    assert(payload<256 && armed && power);
    compare();assert(epd_before_wait(tick,false)==UINT32_MAX && !power && !armed);
    check(0xf7);
    fb[105]^=32;assert(epd_present(fb,EPD_BURST));
    assert(epd_before_wait(tick,false)==2100 && power && !armed);
    tick+=2100;assert(epd_before_wait(tick,true)==UINT32_MAX && !power);
    puts("PASS 30 s Wi-Fi reader, 6.8 s text, analog off at 180 ms, cache cancelled before sleep, fallback 2.1 s");
#endif
    puts("PASS USB digital retention across 6 s, refresh panel LUT, no analog hold, rollover and sleep");
    puts("PASS delayed SPI completion, missing payload IRQ, fragmented stripes, shutdown, unchanged TX bytes");
    puts("PASS page cache analog off at 180 ms, reloaded local restart after a pause, wrap and final power cutoff");
    printf("PASS SSD1677 %u displays, %u partial planes, ping-pong and static RAM, mirrored bytes, no periodic flash, loss recovery, stuck/missing BUSY, idle cutoff, volatile motion LUT\n",activations,partial_windows);
    return 0;
}
