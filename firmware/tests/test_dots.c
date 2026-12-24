/* Numerical checks on the actual card raster, independent of the previews.
 * This is a software measure of local coverage, not a panel measurement. */
#include "photo_raster.h"
#include "jacket_tone.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum { W=144, H=144, SIDE=8, STRIDE=W/8 };
static uint8_t src[W*H],dots[STRIDE*H],again[STRIDE*H];
static photo_errors_t errors;

static int paper(int x,int y)
{
    return (dots[y*STRIDE+x/8]>>(7-(x&7)))&1;
}

int main(void)
{
    photo_source_t image={src,W,H,8};
    double grain=0,bias=0,worst=0,peak=0;
    for(int level=4;level<252;level++){
        memset(src,level,sizeof src);
        assert(photo_raster(dots,STRIDE,W,H,image,PRINT_DIFFUSE,&errors));
        /* Mean brightness error and RMS of overlapping 8 x 8 windows.
         * Roll a column sum to include every possible alignment. */
        int count=0,checkers=0,cols[W]={0};
        double squared=0;
        for(int y=0;y<H;y++){
            int block=0;
            for(int x=0;x<W;x++){
                int v=paper(x,y);
                count+=v;
                checkers+=((x+y)&1)?v:-v;
                cols[x]+=v;
                if(y>=SIDE)cols[x]-=paper(x,y-SIDE);
                block+=cols[x];
                if(x>=SIDE)block-=cols[x-SIDE];
                if(x+1>=SIDE && y+1>=SIDE){
                    double err=block*255.0/(SIDE*SIDE)-level;
                    squared+=err*err;
                }
            }
        }
        double offset=fabs(count*255.0/(W*H)-level);
        /* Normalised checkerboard component. A solid 1x1 grid scores 1. */
        if(count && count<W*H){
            double grid=fabs((double)checkers)/sqrt((double)count*(W*H-count));
            if(grid>peak)peak=grid;
        }
        if(offset>worst)worst=offset;
        bias+=offset;
        grain+=sqrt(squared/((W-SIDE+1)*(H-SIDE+1)));
    }
    printf("coverage 248 shades, 8x8 RMS %.4f, mean bias %.4f, max %.4f\n",
           grain/248,bias/248,worst);
    printf("max checkerboard %.4f\n",peak);
    assert(grain/248<3.52 && bias/248<0.4 && worst<0.9 && peak<0.1);
    /* A repeated render must not flicker. Pure lines across a gradient
     * keep their exact colour, even with incoming error in that row. */
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)
        src[y*W+x]=x%13==0?0:x%13==1?255:(uint8_t)((x*7+y*21)&255);
    assert(photo_raster(dots,STRIDE,W,H,image,PRINT_DIFFUSE,&errors));
    assert(photo_raster(again,STRIDE,W,H,image,PRINT_DIFFUSE,&errors));
    assert(!memcmp(dots,again,sizeof dots));
    for(int y=0;y<H;y++)for(int x=0;x+1<W;x+=13)
        assert(!paper(x,y) && paper(x+1,y));
    /* Sparse, near-ink BKG4 levels must not vanish at a run of black pixels. */
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)
        src[y*W+x]=((x+y)&1)?17:0;
    assert(photo_raster(dots,STRIDE,W,H,image,PRINT_DIFFUSE,&errors));
    int light=0;
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)light+=paper(x,y);
    assert(light>W*H/45 && light<W*H/23);
    /* Odd widths share a byte across rows. Quantisation must never move
     * a pure line-art pixel over its threshold, even next to a half-tone. */
    enum { TW=97,TH=256 };
    uint8_t cache[(TW*TH+1)/2],scan[TW];
    jacket_source_t thumb={NULL,cache,TW,TH,TW,TH};
    memset(cache,0xa5,sizeof cache);
    for(unsigned y=0;y<TH;y++){
        memset(scan,(int)y,sizeof scan);
        jacket_retain(cache,scan,TW,y);
    }
    for(unsigned y=0;y<TH;y++){
        unsigned sum=0;
        for(unsigned x=0;x<TW;x++){
            unsigned q=jacket_light(&thumb,x,y);
            assert((y>=128)==(q>=128));
            if(!(y%17))assert(q==y);
            sum+=q;
        }
        if(y<=119 || y>=136)assert(abs((int)sum-(int)y*TW)<=16);
    }
    puts("PASS tone: constant ramps, fixed paper and ink, deterministic redraw");
    return 0;
}
