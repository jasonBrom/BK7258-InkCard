/* Exercise the real SSD1677 driver. Give the reference B/W mock only the
 * transactions it knows. All other commands are checked here while in
 * an explicitly armed, single-frame, stock four-level test. */
#define bk_spi_write_bytes_async bw_write
#define main other_driver_tests
#include "test_display.c"
#undef main
#undef bk_spi_write_bytes_async
static bool four;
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
                check_bits();stage=7;full4++;
                driving=true;busy_release=tick+simulate_busy;
            }
        }else if(d[0]!=0x03 && d[0]!=0x04 && d[0]!=0x2c)
            return bw_write(id,v,n);
        cmd=d[0];
    }else if(cmd==0x32){
        assert(stage==0 && n==105 && badge_crc32(v,n)==0xb0bee6aeu);stage=1;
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
    bool ok=epd_present_gray_poll(fb,low_plane,force,poll_watch);
    four=false;
    assert(!power && !active && !wait_hook && !base_pending && !repair.armed);
    assert(!synced && !epd_last_rapid() && !epd_motion_pending());
    assert(!busy_bytes && !wrong_origin && !no_arm);
    return ok;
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
    return 0;
}
