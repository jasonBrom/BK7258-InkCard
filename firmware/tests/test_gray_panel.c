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
static bool four,deep,unplugged,undercoat,base_sent,rails_up,binary,drop_after_base;
static unsigned stops,starts,bank,drop_at,pair_bytes[5];
static unsigned pairs;
static unsigned vbd=0xc0; /* power-on Hi-Z, independent of pixel RAM */
static ink_gc16_t shade;
bool board_level(unsigned pin)
{
    if(pin==PIN_USB_PRESENT_N && drop_after_base && base_sent)return true;
    if(pin==PIN_USB_PRESENT_N && drop_at && pairs>=drop_at)return true;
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
        /* In the OSPTEK waveform, paper (11) selects GS0. */
        if(pix==3)assert(vbd==raw);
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
        /* Every pass must give the border the same waveform as a
         * paper pixel, even when the host only reloads picture RAM. */
        if(code==15)assert(vbd==raw);
        seen|=1u<<code;
    }
    assert(binary?seen==0x8001u:seen==65535u);
    if(bank==1){
        memcpy(glass,ram[0],sizeof glass);
        memcpy(ram[0],ram[1],sizeof glass);memcpy(ram[1],glass,sizeof glass);
    }else if(bank==2)memcpy(ram[1],ram[0],sizeof glass);
    else if(bank==3)memcpy(ram[0],ram[1],sizeof glass);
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
                if(pass==2 && g>=1 && g<=3){
                    assert(count==3 && vs==(p==0?(g==2?2u:1u):0u));
                    assert(ticks==(p==0?(g==3?21u:16u):p==1?1u:0u));
                }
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
    if(!four || (undercoat && !base_sent)){
        if(dc && cmd==0x3c){assert(n==1);vbd=d[0];}
        if(!dc && d[0]==0x20){
            if(mode==0xf7)assert(vbd==1);
            if(mode==0xff)assert(vbd==0x80);
        }
    }
    if(!four)return bw_write(id,v,n);
    assert(power && selected && active && !in_flight && !delayed && !credit);
    assert(!driving || badge_due(tick,busy_release));
    if(++events==fault)return -1;
    if(undercoat && !base_sent){
        assert(stage==0);
        if(!dc && d[0]==0x20){
            assert(mode==0xf7 && ready_axes==3 && !ram_x && !ram_y);
            assert(!x0 && !y0 && x1==799 && y1==479);
            assert(!memcmp(ram[0],ram[1],sizeof ram[0]));
            /* Check every native bit against the destination MSB. Use the
             * source, not the driver's rotated buffer, as the oracle. */
            if(!fault){
                for(unsigned y=0;y<480;y++)for(unsigned x=0;x<800;x++)
                    assert(!!(ram[0][y][x/8]&(128u>>(x&7)))==level_bit(fb,x,y));
            }
            base_sent=true;
        }
        return bw_write(id,v,n);
    }
    if(!dc){
        assert(n==1 && d[0]!=0x36 && d[0]!=0x1a && d[0]!=0x30 && d[0]!=0x37);
        if(d[0]==0x20){
            assert(!x0 && !y0 && x1==799 && y1==479);
            if(mode==0xc0){
                assert(stage==4 && !rails_up && !pairs && bytes24==48000 && bytes26==48000);
                stage=5;rails_up=true;starts++;
            }else if(mode==0x03){
                assert(deep && rails_up && (stage==7 || drop_at));
                rails_up=false;stops++;
            }else{
                assert(mode==(deep?4:0xc7) && rails_up && stage==6);
                assert(ready_axes==3 && !ram_x && !ram_y && bytes24==bytes26);
                if(deep){
                    assert(pairs<5 && bytes24<=48000);
                    pair_bytes[pairs]=bytes24+bytes26;
                    if(!fault)check_digit(pairs);
                    pairs++;
                }else{check_bits();full4++;rails_up=false;}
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
        if(cmd==0x24){assert(stage==4 && bytes26);bytes24+=n;}
        if(cmd==0x21){assert(stage==(pairs?4u:5u) && n==2 && !d[0] && !d[1]);stage=6;}
        if(cmd==0x3c){assert(stage==0 && n==1);vbd=d[0];}
        /* A retained B/W controller is put to sleep before cold start. */
        if(cmd==0x10 && stage){assert(!rails_up && stage==7 && n==1 && d[0]==3);stage=8;}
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
    pairs=stops=starts=0;
    vbd=0xc0;
    base_sent=rails_up=false;
    bool ok=deep?epd_present_gc16_poll(fb,low_plane,&shade,undercoat,poll_watch):
                  epd_present_gray_poll(fb,low_plane,force,poll_watch);
    assert(!gray_more);
    if(ok && events && deep)assert(starts==1 && stops==1 && !rails_up && base_sent==undercoat);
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
    assert(!epd_present_gc16_poll(fb,low_plane,&shade,undercoat,poll_watch));
    unplugged=false;
    assert(!epd_present_gc16_poll(fb,low_plane,NULL,false,poll_watch));
    assert(epd_gray_available());
    deep=true;
    assert(draw(0,true) && stage==8 && pairs==5 && epd_last_full());
    unsigned total=events;
    assert(total>440 && badge_crc32(shade.fine,sizeof shade.fine)==initial);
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
    for(drop_at=1;drop_at<5;drop_at++){
        assert(!draw(0,true) && !epd_gray_available() && pairs==drop_at && !rails_up);
        assert(!draw(0,true) && !events);
        gray_fault=false;
    }
    drop_at=0;
    /* Random binary text, a non-byte-aligned book and isolated corner
     * antialiasing. Even controllers that swap or mirror RAM must see
     * exactly the same selected row for every one of the 384000 pixels. */
    memcpy(low_plane,fb,sizeof fb);memcpy(shade.fine[0],fb,sizeof fb);memcpy(shade.fine[1],fb,sizeof fb);
    binary=true;
    assert(draw(0,true) && pair_bytes[0]==96000 && !pair_bytes[1] && !pair_bytes[4]);
    binary=false;
    for(unsigned y=139;y<539;y++)for(unsigned x=101;x<379;x++){
        unsigned j=y*60+x/8,mask=128u>>(x&7);
        if((x+y)&1)shade.fine[0][j]^=mask;
        if(y&2)shade.fine[1][j]^=mask;
        if(x&4)low_plane[j]^=mask;
    }
    shade.fine[0][0]^=128;shade.fine[1][47999]^=1;
    for(bank=0;bank<4;bank++)for(unsigned prep=0;prep<2;prep++){
        undercoat=prep!=0;
        assert(draw(0,true) && pairs==5 && stage==8);
        assert(pair_bytes[0]==96000 && pair_bytes[1]>27000 && pair_bytes[1]<34000);
        for(unsigned i=2;i<5;i++)assert(pair_bytes[i]==pair_bytes[1]);
    }
    bank=0;
    unsigned whole=events;
    printf("PASS GC16 shelf %u bytes instead of 480000, both preparations, both polarities and 4 RAM histories\n",96000+pair_bytes[1]*4);
    for(unsigned i=1;i<=whole-2;i++){
        gray_fault=false;
        assert(!draw(i,true) && events==i && !epd_gray_available());
        assert(!draw(0,true) && !events);
    }
    printf("PASS GC16 single target MSB baseline, %u failure positions\n",whole-2);
    /* USB loss immediately after the baseline must prevent all five steps. */
    gray_fault=false;drop_after_base=true;
    assert(!draw(0,true) && base_sent && !epd_gray_available() && !pairs && !starts);
    drop_after_base=false;
    gray_fault=false;check(0xf7);
    /* Losing the baseline handshake must prevent all five steps. */
    gray_fault=false;simulate_busy=0;skip_busy=true;
    assert(!draw(0,true) && !epd_gray_available() && !pairs && !starts);
    skip_busy=false;simulate_busy=25;check(0xf7);
    undercoat=false;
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
    puts("PASS SSD1677 border follows paper across 4G, GC16, F7 and FF");
    return 0;
}
