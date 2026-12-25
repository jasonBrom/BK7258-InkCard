#include <assert.h>
#include <stdio.h>
#include "module.h"

static void load(uint8_t *p)
{
    FILE *f=fopen("../examples/summit/G01.IGP","rb");
    assert(f && fread(p,1,256,f)==256 && fgetc(f)==EOF);
    fclose(f);
    assert(igp_check(p,256));
}
static void bad(uint8_t *p)
{
    uint32_t hash=badge_crc32(p+8,248);
    for(unsigned i=0;i<4;i++)p[4+i]=(uint8_t)(hash>>(8*i));
    assert(!igp_check(p,256));
}
static void bounds(void)
{
    uint8_t p[256],copy[256];load(p);
    for(unsigned n=0;n<256;n++)assert(!igp_check(p,n));
    for(unsigned n=0;n<2048;n++){
        memcpy(copy,p,256);copy[n/8]^=1u<<(n%8);
        assert(!igp_check(copy,256));
    }
    const unsigned positions[]={8,9,10,11,12,14,16,47,48,63,64,67,79,86,88,255};
    for(unsigned i=0;i<sizeof positions/sizeof positions[0];i++){
        memcpy(copy,p,256);copy[positions[i]]=255;bad(copy);
    }
    for(int i=0;i<2;i++){memcpy(copy,p,256);memset(copy+48,i,16);bad(copy);}
}
/* Pair each input at most once. This independent reference looks forward
 * on a compacted row, not backward into the output buffer. */
static void lanes(void)
{
    for(unsigned d=0;d<4;d++)for(unsigned code=0;code<10000;code++){
        unsigned value=code,n=0,size=0,score=0;
        uint8_t src[4],packed[4],dst[4]={0};
        ridge_board_t b={.seed=5,.spawn=16};
        for(unsigned i=0;i<4;i++){
            src[i]=value%10;value/=10;
            b.tile[ridge_index(d,2,i)]=src[i];
            if(src[i])packed[n++]=src[i];
        }
        for(unsigned i=0;i<n;i++){
            uint8_t x=packed[i];
            if(i+1<n && x==packed[i+1]){i++;x++;score+=1u<<x;}
            dst[size++]=x;
        }
        bool moved=!!memcmp(src,dst,4);
        assert(ridge_slide(&b,d)==moved);
        assert(b.score==score && b.moves==moved);
        if(moved && !memchr(dst,10,4)){
            assert(!dst[3] && b.spawn==ridge_index(d,2,3));
            dst[3]=2;
        }else assert(b.spawn==16);
        for(unsigned i=0;i<4;i++)assert(b.tile[ridge_index(d,2,i)]==dst[i]);
        assert(b.state==(memchr(dst,10,4)?RIDGE_WON:RIDGE_PLAY));
    }
}
int main(void)
{
    bounds();lanes();
    uint8_t p[256];load(p);
    for(unsigned i=0;i<65536;i++){
        ridge_board_t b;ridge_init(&b,p+68,i);
        assert(!ridge_slide(&b,4));
        assert(ridge_slide(&b,RIDGE_LEFT) && b.score==256);
        assert(ridge_slide(&b,RIDGE_UP) && b.score==768);
        assert(ridge_slide(&b,RIDGE_UP));
        assert(b.state==RIDGE_WON && b.tile[0]==10 && b.moves==3 && b.spawn==16);
        /* Extra pairs can merge off the winning lane for other seeds. */
        assert(b.score==1792 || b.score==1796 || b.score==1800);
        if(i==413)assert(b.score==1792);
        for(unsigned dir=0;dir<4;dir++)assert(!ridge_slide(&b,dir));
    }
    /* One complete climb from the three small tiles. Share this trace
     * with the phone and browser tests to catch RNG or turn drift. */
    FILE *route=fopen("../examples/summit/replay.txt","r");assert(route);
    ridge_board_t b;ridge_init(&b,p+48,1);
    const char *keys="URDL";
    for(int ch;(ch=fgetc(route))!=EOF;){
        if(ch=='\n' || ch=='\r')continue;
        const char *move=strchr(keys,ch);
        assert(move && ridge_slide(&b,(unsigned)(move-keys)));
    }
    fclose(route);
    assert(b.state==RIDGE_WON && b.moves==456 && b.score==9192 && b.tile[3]==10);
    puts("PASS IGP2 2048 bit flips, bounds with valid CRC, 40000 lanes, 65536 summit seeds, 456-move climb");
}