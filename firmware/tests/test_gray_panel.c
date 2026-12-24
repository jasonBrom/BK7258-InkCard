/* Exercise the real SSD1677 driver. Give the reference B/W mock only the
 * transactions it knows. All other commands are checked here while in
 * an explicitly armed 4G or experimental temporal test. */
#define bk_spi_write_bytes_async bw_write
#define main other_driver_tests
#define board_level ordinary_level
#include "test_display.c"
#undef main
#undef board_level
#undef bk_spi_write_bytes_async
#include "ink_gc16.h"
static bool four,deep,unplugged;
static unsigned pairs;
static ink_gc16_t shade;
bool board_level(unsigned pin)
{
    return pin==PIN_USB_PRESENT_N?unplugged:ordinary_level(pin);
}
static unsigned stage,bytes26,bytes24,events,fault,full4;
static uint8_t low_plane[BADGE_FB_SIZE];
static bool level_bit(const uint8_t *p,unsigned x,unsigned y)
{
    return (p[(799-x)*60+(479-y)/8]&(128u>>((479-y)&7)))!=0;
}
static void check_bits(void)
{
    unsigned seen=0;
    for(unsigned y=0;y<480;y++)for(unsigned x=0;x<800;x++){
        unsigned bit=128u>>(x&7);
        unsigned pix=(level_bit(fb,x,y)?2u:0u)+level_bit(low_plane,x,y);
        unsigned raw=((ram[1][y][x/8]&bit)?2u:0u)+!!(ram[0][y][x/8]&bit);
        assert(pix+raw==3);
        seen|=1u<<pix;
    }
    assert(seen==15);
}
/* Independent receiver. Decode the actual SPI memories as the SSD1677
 * indexes its four rows. Verify every native pixel, including the seam. */
static void check_digit(unsigned pass)
{
    const unsigned bits[]={0,2,4,2,0};
    unsigned seen=0;
    for(unsigned y=0;y<480;y++)for(unsigned x=0;x<800;x++){
        unsigned bit=128u>>(x&7);
        unsigned code=8*level_bit(fb,x,y)+4*level_bit(low_plane,x,y)+
                      2*level_bit(shade.fine[0],x,y)+level_bit(shade.fine[1],x,y);
        unsigned raw=2*!!(ram[1][y][x/8]&bit)+!!(ram[0][y][x/8]&bit);
        assert(raw==((ink16_exposure[code]>>bits[pass])&3u));
        seen|=1u<<code;
    }
    assert(seen==65535);
}
static unsigned last_light[16],pos[16],neg[16],frames;
static void check_wave(const uint8_t *w,unsigned pass)
{
    static const unsigned weights[]={1,4,16,4,1};
    assert(pass<5);
    if(!pass){
        memset(pos,0,sizeof pos);memset(neg,0,sizeof neg);
        memset(last_light,0,sizeof last_light);frames=0;
    }
    for(unsigned g=0;g<10;g++){
        assert(w[40+g]==0 && w[100+g/2]==0x88);
        unsigned count=w[54+5*g]+1;
        assert(count<=3);
        for(unsigned t=0;t<count;t++)for(unsigned p=0;p<4;p++){
            unsigned ticks=w[50+5*g+p];
            assert(ticks<=21);
            frames+=ticks;
            for(unsigned shade_index=0;shade_index<16;shade_index++){
                unsigned row=(ink16_exposure[shade_index]/weights[pass])%4u;
                unsigned vs=(w[10*row+g]>>(6-2*p))&3;
                assert(vs!=3);
                if(vs==1){pos[shade_index]+=ticks;last_light[shade_index]=0;}
                if(vs==2){neg[shade_index]+=ticks;last_light[shade_index]+=ticks;}
            }
        }
    }
    if(pass==4){
        assert(frames==300);
        for(unsigned k=0;k<16;k++){
            assert(pos[k]==111 && neg[k]==111);
            assert(last_light[k]==ink16_exposure[k]);
            assert(k?last_light[k]>last_light[k-1]:!last_light[k]);
        }
        assert(last_light[15]==63);
    }
}
int bk_spi_write_bytes_async(spi_id_t id,const void *v,uint32_t n)
{
    const uint8_t *d=v;
    if(!four)return bw_write(id,v,n);
    assert(power && selected && active && !in_flight && !delayed && !credit);
    assert(!driving || badge_due(tick,busy_release));
    if(++events==fault)return -1;
    if(!dc){
        assert(n==1 && d[0]!=0x36 && d[0]!=0x1a && d[0]!=0x30 && d[0]!=0x37);
        if(d[0]==0x20){
            assert(!x0 && !y0 && x1==799 && y1==479);
            assert(bytes24==48000 && bytes26==48000);
            if(mode==0xc0){assert(stage==4);stage=5;}
            else{
                assert(mode==0xc7 && stage==6 && ready_axes==3 && !ram_x && !ram_y);
                if(deep){
                    assert(pairs<5);
                    if(!fault)check_digit(pairs);
                    pairs++;
                }else{check_bits();full4++;}
                stage=7;
                driving=true;busy_release=tick+simulate_busy;
            }
        }else if(d[0]!=0x03 && d[0]!=0x04 && d[0]!=0x2c)
            return bw_write(id,v,n);
        cmd=d[0];
    }else if(cmd==0x32){
        assert(n==105);
        if(deep){
            assert(stage==(pairs?7u:0u));
            check_wave(d,pairs);
            stage=pairs?4u:1u;
            bytes24=bytes26=0;
        }else{assert(stage==0 && badge_crc32(v,n)==0xb0bee6aeu);stage=1;}
    }else if(cmd==0x03){
        assert(stage==1 && n==1 && d[0]==0x17);stage=2;
    }else if(cmd==0x04){
        assert(stage==2 && n==3 && d[0]==0x41 && d[1]==0xa8 && d[2]==0x32);stage=3;
    }else if(cmd==0x2c){
        assert(stage==3 && n==1 && d[0]==0x30);stage=4;
    }else{
        if(cmd==0x26){assert(stage==4 && !bytes24);bytes26+=n;}
        if(cmd==0x24){assert(stage==4 && bytes26==48000);bytes24+=n;}
        if(cmd==0x21){assert(stage==5 && n==2 && !d[0] && !d[1]);stage=6;}
        if(cmd==0x3c)assert(n==1 && !d[0]);
        /* A retained B/W controller is put to sleep before cold start. */
        if(cmd==0x10 && stage){assert(stage==7 && n==1 && d[0]==3);stage=8;}
        return bw_write(id,v,n);
    }
    done(id,NULL);
    return 0;
}
#include "display.c"

static bool draw(unsigned drop,bool force)
{
    assert(!four);
    four=true;stage=bytes26=bytes24=events=0;fault=drop;
    pairs=0;
    bool ok=deep?epd_present_gc16_poll(fb,low_plane,&shade,poll_watch):
                  epd_present_gray_poll(fb,low_plane,force,poll_watch);
    assert(!gray_more);
    four=false;
    assert(!power && !active && !wait_hook && !base_pending && !repair.armed);
    assert(!synced && !epd_last_rapid() && !epd_motion_pending());
    assert(!busy_bytes && !wrong_origin && !no_arm);
    return ok;
}
static void temporal(void)
{
    gray_fault=false;skip_busy=false;simulate_busy=28;
    for(unsigned i=0;i<sizeof fb;i++){
        shade.fine[0][i]=(uint8_t)(i*101u+i/3);
        shade.fine[1][i]=(uint8_t)(i*51u+i/7);
    }
    uint32_t initial=badge_crc32(shade.fine,sizeof shade.fine);
    unplugged=true;
    assert(!epd_present_gc16_poll(fb,low_plane,&shade,poll_watch));
    unplugged=false;
    assert(!epd_present_gc16_poll(fb,low_plane,NULL,poll_watch));
    assert(epd_gray_available());
    deep=true;
    assert(draw(0,true) && stage==8 && pairs==5 && epd_last_full());
    unsigned total=events;
    assert(total>460 && badge_crc32(shade.fine,sizeof shade.fine)==initial);
    /* Identical MSBs cannot suppress a factory 4G after an experiment. */
    deep=false;
    assert(draw(0,false) && stage==8);
    deep=true;
    assert(draw(0,true) && pairs==5);
    check(0xf7);
    for(unsigned i=1;i<=total-2;i++){
        gray_fault=false;
        assert(!draw(i,true) && events==i && !epd_gray_available());
        assert(!draw(0,true) && !events);
        if(i%16==0 || i==total-2)check(0xf7);
    }
    gray_fault=false;
    simulate_busy=0;skip_busy=true;
    assert(!draw(0,true) && !epd_gray_available() && pairs==1);
    skip_busy=false;simulate_busy=25;check(0xf7);
    gray_fault=false;
    simulate_busy=16020;assert(!draw(0,true) && blocked && pairs==1);
    assert(!epd_update(fb));
    tick+=16020;simulate_busy=25;check(0xf7);
    printf("PASS GC16 five pairs, 16 time codes, 111/111 counters, %u failure positions, USB, BUSY and recovery\n",total-2);
}
int main(void)
{
    simulate_busy=30;no_cache=false;
    for(unsigned i=0;i<sizeof fb;i++){
        fb[i]=(uint8_t)(i*23u+i/9);low_plane[i]=(uint8_t)(i*13u+i/17);
    }
    assert(epd_gray_available() && !epd_present_gray_poll(NULL,low_plane,false,NULL));
    /* Keep a B/W controller lease then switch into a gray session. */
    assert(epd_present(fb,EPD_BURST|EPD_USB_CACHE) && power);
    assert(draw(0,false) && stage==8 && epd_last_full() && drive_visits && full4==1);
    assert(draw(0,false) && !events && !epd_last_full());
    assert(draw(0,true) && stage==8 && full4==2);
    low_plane[376]^=32;
    assert(draw(0,false) && stage==8 && full4==3);
    assert(epd_present(fb,EPD_RAPID|EPD_PLAY|EPD_PHASE) && mode==0xf7 && epd_last_full());
    compare();
    fb[7]^=16;
    assert(epd_update(fb) && !epd_last_full() && mode==0xff);
    compare();
    assert(draw(0,true) && stage==8);
    unsigned all=events;
    /* Break every SPI submission before deep sleep. Require an interlock,
     * zero retries, and a full B/W recovery even on an unchanged high plane. */
    for(unsigned drop=1;drop<=all-2;drop++){
        gray_fault=false;
        assert(!draw(drop,true) && events==drop && !epd_gray_available());
        assert(!draw(0,false) && !events);
        check(0xf7);
    }
    gray_fault=false;
    simulate_busy=0;skip_busy=true;
    assert(!draw(0,true) && !epd_gray_available());
    skip_busy=false;simulate_busy=40;check(0xf7);
    gray_fault=false;
    simulate_busy=16000;assert(!draw(0,true) && blocked);
    assert(!epd_update(fb));
    tick+=16000;simulate_busy=25;
    check(0xf7);
    printf("PASS 4-level SPI, both planes, %u fail points, BUSY and B/W recovery\n",all-2);
    temporal();
    return 0;
}
