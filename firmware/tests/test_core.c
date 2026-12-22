#include "terminal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    static uint8_t buf[BADGE_FB_SIZE+2];
    assert(badge_crc32("123456789",9)==0xCBF43926u);
    {
    uint32_t serial=UINT32_MAX,seed=4;
    for(unsigned j=0;j<4096;j++){
        if(j<100 || j%257==0)assert(badge_crc32(buf,j)==~serial);
        seed=1664525u*seed+1013904223u;
        buf[j]=(uint8_t)(seed>>24);
        serial^=buf[j];
        for(int k=0;k<8;k++)serial=(serial>>1)^((0u-(serial&1u))&0xedb88320u);
    }
    assert(badge_crc32(buf,4096)==~serial);
    for(unsigned offset=0;offset<8;offset++){
        serial=UINT32_MAX;
        for(unsigned j=0;j<=4096-offset;j++){
            if(j<=72 || !(j%53u) || j==4096-offset)assert(badge_crc32(buf+offset,j)==~serial);
            if(offset+j==4096)break;
            serial^=buf[offset+j];
            for(int k=0;k<8;k++)serial=(serial>>1)^((0u-(serial&1u))&0xedb88320u);
        }
    }
    }
    memset(buf,0,sizeof buf);
    assert(badge_battery_mv(0)==0 && badge_battery_mv(885)==4189);
    assert(!display_power_ok(false,0) && !display_power_ok(false,2499));
    assert(display_power_ok(false,2500) && display_power_ok(false,3000));
    assert(!scan_power_ok(false,3399) && scan_power_ok(false,3400));
    assert(!scan_power_ok(false,0) && scan_power_ok(true,0));
    assert(display_power_ok(false,3400) && !display_power_ok(false,4800) && display_power_ok(true,0));
    key_filter_t k={0};
    assert(!key_pressed(&k,true,5));
    assert(!key_pressed(&k,false,8));
    assert(!key_pressed(&k,true,12) && !key_pressed(&k,true,41));
    assert(key_pressed(&k,true,42) && !key_pressed(&k,true,8000));
    assert(!key_pressed(&k,false,8001) && !key_pressed(&k,false,8031));
    assert(!key_pressed(&k,true,0xfffffff8u) && key_pressed(&k,true,22));
    assert(navigate(ENV_PAGE,PIN_LEFT)==HUB_PAGE && navigate(HUB_PAGE,PIN_RIGHT)==ENV_PAGE);
    assert(navigate(VOICE_PAGE,PIN_KEY)==ENV_PAGE);
    assert(gas_state(false,true,true)==GAS_NO_SAMPLE && gas_state(true,false,true)==GAS_HEATING);
    assert(gas_state(true,true,false)==GAS_INVALID && gas_state(true,true,true)==GAS_VALID);
    refresh_t r={.pending=true};
    refresh_result(&r,0xffffff00u,false);
    assert(r.pending && refresh_wait(&r,0xffffff01u)==29999);
    assert(refresh_wait(&r,(uint32_t)(0xffffff00u+30000u))==0);
    refresh_result(&r,100,true);
    assert(!r.pending && refresh_wait(&r,210)==29890);
    assert(can_vote_sleep(false,true,true,true));
    assert(!can_vote_sleep(true,true,true,true) && !can_vote_sleep(false,true,true,false));
    assert(!can_vote_sleep(false,false,true,true) && !can_vote_sleep(false,true,false,true));
    memset(buf,0xff,sizeof(buf));
    uint8_t *pixels=buf+1;
    badge_pixel(pixels,0,0,true); badge_pixel(pixels,479,799,true);
    badge_pixel(pixels,480,800,true); badge_text(pixels,470,796,"AA",3);
    assert(buf[0]==255 && buf[sizeof(buf)-1]==255 && pixels[0]==0x7f);
    uint8_t head[12]={'B','K','G','1',0xe0,1,0x20,3};
    uint32_t crc=badge_crc32(pixels,BADGE_FB_SIZE);
    for (int i=0;i<4;++i) head[8+i]=(uint8_t)(crc>>(i*8));
    assert(image_valid(head,pixels,BADGE_FB_SIZE));
    assert(!image_valid(head,pixels,BADGE_FB_SIZE-1));
    head[5]=0; assert(!image_valid(head,pixels,BADGE_FB_SIZE)); head[5]=1;
    pixels[10]^=1; assert(!image_valid(head,pixels,BADGE_FB_SIZE));
    static uint8_t ref[BADGE_FB_SIZE];
    memcpy(ref,pixels,sizeof ref);
    unsigned seed=3;
    for(int trial=0;trial<2000;trial++){
        seed=1664525u*seed+1013904223u;
        int x=(int)(seed%543)-40,y=(int)((seed>>10)%881)-60;
        int w=(int)((seed>>4)%123)-10,h=(int)((seed>>22)%87)-5;
        bool black=!(seed&1u);
        if(!(trial%25))w=480;
        if(!(trial%61))h=800;
        badge_rect(pixels,x,y,w,h,black);
        for(int j=0;j<h;j++)for(int i=0;i<w;i++)badge_pixel(ref,x+i,y+j,black);
        assert(!memcmp(pixels,ref,sizeof ref) && buf[0]==255 && buf[sizeof(buf)-1]==255);
    }
    badge_rect(pixels,INT32_MIN,INT32_MIN,INT32_MAX,INT32_MAX,true);
    assert(!memcmp(pixels,ref,sizeof ref));
    puts("PASS 2000 clipped rectangles bit-identical to pixel reference");
    puts("PASS core: key bounce/hold/release and wrap, navigation, divider, voltage gate, gas flags, refresh retry/throttle, sleep gate, image header/CRC, frame bounds");
}
