/* Linux process CPU only. No serial devices or panel timings. Compare
 * identical UTF-8 books with ordinary and speculative rendering. */
#define _POSIX_C_SOURCE 200809L
#include "ui_fixtures.h"
#include "../project/ap/ui.c"
#include <time.h>
#include <inttypes.h>
enum { PAGES=48 };
static uint8_t image[BADGE_FB_SIZE];
static uint32_t digest[PAGES];
static char input[130000];
static const char *const short_lines[]={
    "早晨六点半，山口的云慢慢向西散开。远处有人敲门，又有人轻声说起昨夜的雨。",
    "屋里那只老钟还在走。我又听了几秒，发现是雨滴在窗沿上落下的声音。",
    "沿着河岸走到桥头，天已经亮了。回头时才看清水面上的小船。",
    "上山的路分成了两条，一条向南，另一条绕过湿漉漉的石坡，再去往竹林。",
    "如果一直向前，越过最后一道缓坡，能不能在日落前抵达山的另一面？",
};
static uint64_t ns(void)
{
    struct timespec start;
    int ok=clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&start);
    assert(!ok);
    return start.tv_sec*UINT64_C(1000000000)+start.tv_nsec;
}
static void build_text(unsigned mix)
{
    char *p=input;uint32_t seed=911;
    while((p-input)<120000){
        seed=seed*1664525u+1013904223u;
        if(mix==0){
            size_t i=(seed>>8)%COUNT(short_lines),n=strlen(short_lines[i]);
            memcpy(p,short_lines[i],n);p+=n;
        }else{
            unsigned u=0x4e00u+(((seed>>8)&0xffffu)%(mix==1?1700u:20976u));
            *p++=(char)(224u|(u>>12));
            *p++=(char)(128u|((u>>6)&63));
            *p++=(char)(128u|(u&63));
        }
    }
    *p=0;book_text=input;
}
static void run(unsigned mix,unsigned big,unsigned speculative)
{
    model_t m={.mv=3830,.status=1,.view=READING,.page=BOOK_PAGE};
    book_open();
    assert(book_external() && book_total()>PAGES && !book_error());
    if(big)book_resize();
    ui_ahead_stop();
    if(!speculative)ahead.failed=true;
    memset(sets,0,sizeof sets);
    ui_render(image,&m);
    for(unsigned i=0;i<PAGES;i++){
        uint64_t start=ns(),idle=0,peak=0,rows=0;
        if(speculative){
            while(ahead.building){
                uint64_t at=ns();ui_ahead_step();
                uint64_t time=ns()-at;
                if(time>peak)peak=time;
                ++rows;
            }
            assert(ahead.ready && ahead.next.target==book_page()+1);
            idle=ns()-start;
        }
        start=ns();
        book_turn_deferred(1);ui_render(image,&m);
        uint64_t ticks=ns()-start;
        uint32_t crc=badge_crc32(image,sizeof image);
        if(speculative)assert(crc==digest[i]);else digest[i]=crc;
        printf("%u %u %u %u %"PRIu64" %"PRIu64" %"PRIu64" %"PRIu64" %08"PRIX32"\n",
             mix,big,speculative,i,ticks,idle,rows,peak,crc);
    }
    ui_ahead_stop();book_close();
}
int main(void)
{
    for(unsigned mix=0;mix<3;mix++){
        build_text(mix);
        for(unsigned size=0;size<2;size++){
            run(mix,size,0);run(mix,size,1);
        }
    }
}
