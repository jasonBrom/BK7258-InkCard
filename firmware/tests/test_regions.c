/* Independent bit reference and unpruned optimum. Link only the pure
 * helpers from the display driver, never write SPI registers in this test. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "display.c"

static uint32_t state=0xa195ec4b;
static unsigned next32(void)
{
    state^=state<<13;state^=state>>17;state^=state<<5;
    return state;
}

static uint8_t a[BADGE_FB_SIZE+3],b[BADGE_FB_SIZE+3];
static unsigned tried;
static void check_band(const uint8_t *p,unsigned band,unsigned left,unsigned right)
{
    const uint8_t *q=shown;
    band_t v=scan_rows(p,band,left,right);
    unsigned start=480,end=0;
    for(unsigned x=left*8;x<right*8;x++){
        for(unsigned y=0;y<8;y++){
            unsigned i=480*band+y*60+x/8;
            if(!((p[i]^q[i]) & (128u>>(x&7))))continue;
            if(x<start)start=x;
            end=x+1;
            break;
        }
    }
    assert(v.hi==end);
    assert(!end || start==v.lo);
    tried++;
}
static uint64_t ref_tile(const uint8_t *p)
{
    uint64_t z=0;
    for(unsigned y=0;y<8;y++)for(unsigned x=0;x<8;x++){
        unsigned bit=(p[-(int)(y*60)]>>x)&1u;
        z|=(uint64_t)bit<<(8*x+7-y);
    }
    return z;
}
static void check_tile(void)
{
    for(unsigned t=0;t<65600;t++){
        uint8_t *q=b+420+t%4;
        for(unsigned i=0;i<8;i++){
            q[-(int)i*60]=t<64 ? (t/8==i?1u<<(t%8):0):t==64?0xff:t==65?0:(uint8_t)next32();
        }
        assert(tile(q)==ref_tile(q));
    }
}
static void check_scan(void)
{
    for(unsigned align=0;align<4;align++){
        shown=a+align;
        uint8_t *q=b+(3-align);
        for(unsigned i=0;i<BADGE_FB_SIZE;i++)q[i]=shown[i]=(uint8_t)next32();
        for(unsigned k=0;k<480;k++){
            unsigned y=align==0?0:align==1?799:next32()%800;
            unsigned i=y*60+k/8;
            q[i]^=128u>>(k&7);
            check_band(q,y/8,0,60);
            check_band(q,y/8,0,18);
            check_band(q,y/8,18,60);
            q[i]=shown[i];
        }
        for(unsigned k=0;k<3200;k++){
            unsigned band=next32()%100,l=next32()%60,r=l+1+next32()%(60-l);
            unsigned n=k%11;
            for(unsigned j=0;j<n;j++)q[band*480+next32()%480]^=(uint8_t)next32();
            check_band(q,band,l,r);
            check_band(q,band,0,60);
            check_band(q,band,0,18);
            check_band(q,band,18,60);
            memcpy(q+band*480,shown+band*480,480);
        }
    }
}

/* Independent quadratic reference with exactly the driver's tie break.
 * It never uses bounding-box shortcuts or prefix lower bounds. */
static void check_dp(void)
{
    for(unsigned k=0;k<6000;k++){
        span_t p[BANDS];
        unsigned n=0;
        unsigned chance=(next32()%100)+1;
        unsigned l=next32()%480, h=l+1u+next32()%(480-l);
        for(unsigned i=0;i<100;i++){
            if(k%11 && next32()%100>=chance && (n || i!=99))continue;
            if(k%11>2 && (k%4 || next32()%6==0)){
                l=next32()%480;h=l+1u+next32()%(480-l);
            }
            p[n++]=(span_t){i,l,h};
        }
        unsigned budget=1+next32()%MAX_WINDOWS,bytes=0;
        area_t areas[MAX_WINDOWS];
        unsigned found=arrange(p,n,areas,&bytes,budget);
        unsigned penalty=(n<=2 && INK_WINDOW_COST>48)?48u:INK_WINDOW_COST;
        for(;;){
            unsigned dp[101]={0},path[101]={0};
            for(unsigned i=1;i<=n;i++){
                dp[i]=UINT32_MAX;
                unsigned lo=480,hi=0;
                for(unsigned j=i;j;){
                    --j;
                    if(lo>p[j].lo)lo=p[j].lo;
                    if(hi<p[j].hi)hi=p[j].hi;
                    unsigned cost=dp[j]+(p[i-1].index-p[j].index+1u)*(hi-lo)+penalty;
                    if(cost<=dp[i]){dp[i]=cost;path[i]=j;}
                }
            }
            unsigned count=0;
            for(unsigned i=n;i;i=path[i])count++;
            if(count>budget){penalty*=2;continue;}
            unsigned payload=dp[n]-count*penalty;
            if(payload+(count-1u)*INK_WINDOW_COST>=BADGE_FB_SIZE){
                assert(!found && bytes==BADGE_FB_SIZE);
            }else{
                assert(found==count && bytes==payload);
                unsigned sum=0,idx=0;
                for(unsigned i=n;i;i=path[i]){
                    area_t w=areas[idx++];
                    assert(w.x==792u-p[i-1].index*8u && w.x+w.w==800u-p[path[i]].index*8u);
                    for(unsigned j=path[i];j<i;j++)assert(w.y<=480u-p[j].hi && w.y+w.h>=480u-p[j].lo);
                    sum+=w.w*w.h/8u;
                }
                assert(sum==payload);
            }
            break;
        }
    }
}

int main(void)
{
    check_tile();
    check_scan();
    check_dp();
    printf("PASS 65600 tile transposes, %u changed bands incl. 144 px and unaligned, 6000 window optima\n",tried);
    return 0;
}
