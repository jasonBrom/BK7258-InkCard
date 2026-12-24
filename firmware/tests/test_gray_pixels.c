#include "gray_raster.h"
#include <assert.h>
#include <stdio.h>

static uint8_t pixels[BADGE_FB_SIZE*8],high[BADGE_FB_SIZE],ref[BADGE_FB_SIZE];
static gray_job_t job;
static unsigned level(unsigned x,unsigned y)
{
    unsigned i=y*60+x/8,b=128u>>(x&7);
    return 2*!!(high[i]&b)+!!(job.low[i]&b);
}
static void reset(void)
{
    memset(high,255,sizeof high);
    memset(&job,0,sizeof job);
}
static void solids(void)
{
    const unsigned w=96,h=96;
    photo_source_t source={pixels,w,h,8};
    unsigned worst=0;
    for(unsigned value=0;value<256;value++){
        memset(pixels,value,w*h);
        for(unsigned mode=0;mode<2;mode++){
            reset();
            assert(gray_image(&job,high,9,20,w,h,&source,NULL,mode,false));
            unsigned sum=0;
            for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
                unsigned v=level(x+9,y+20);
                if(!mode)assert(v==gray_step(value));
                assert(v>=value/85 && v<=(value+84)/85);
                sum+=v*85;
            }
            if(mode){
                unsigned error=gray_gap(sum,value*w*h);
                if(error>worst)worst=error;
            }
        }
    }
    assert(worst*2<=w*h);
    printf("PASS 256 flat fields, adjacent gray values only, max mean error %.2f / 255\n",
           (double)worst/(w*h));
}
static void geometry(void)
{
    photo_source_t p={pixels,48,48,8};
    reset();
    for(unsigned y=0;y<48;y++)for(unsigned x=0;x<48;x++)pixels[y*48+x]=x>y?255:0;
    assert(gray_image(&job,high,0,0,48,48,&p,NULL,false,false));
    for(unsigned x=2;x<46;x++){
        assert(level(x,x)==1 && level(x,x-1)==2);
        assert(level(x,x-2)==3 && level(x,x+1)==0);
    }
    reset();
    for(unsigned y=0;y<48;y++)for(unsigned x=0;x<48;x++)
        pixels[y*48+x]=((x>=10 && x<27 && y>=15 && y<26) || x==43 || y==37)?0:255;
    assert(gray_image(&job,high,5,7,48,48,&p,NULL,true,false));
    gray_finish(&job,high);
    for(unsigned y=0;y<48;y++)for(unsigned x=0;x<48;x++)
        assert(level(x+5,y+7)==(pixels[y*48+x]?3u:0u));
    /* Anti-alias monochrome UI without graying rectangles or one-pixel rules. */
    reset();
    for(unsigned y=0;y<48;y++)for(unsigned x=0;x<48;x++)gray_bit(high+60*y,x,pixels[y*48+x]);
    for(unsigned y=75;y<112;y++)for(unsigned x=0;x<64;x++)gray_bit(high+60*y,x,x>y-64);
    gray_finish(&job,high);
    for(unsigned y=0;y<48;y++)for(unsigned x=0;x<48;x++)
        assert(level(x,y)==(pixels[y*48+x]?3u:0u));
    for(unsigned y=76;y<111;y++)assert(level(y-64,y)==1 && level(y-63,y)==2);
    /* Source has one-pixel checkerboard texture. Reduce in luminance, not bits. */
    reset();
    for(unsigned y=0;y<48;y++)for(unsigned x=0;x<48;x++)pixels[y*48+x]=((x^y)&1)*255;
    assert(gray_image(&job,high,14,0,24,24,&p,NULL,false,false));
    for(unsigned y=0;y<24;y++)for(unsigned x=0;x<24;x++)assert(level(x+14,y)==2);
    reset();
    uint8_t small[]={0,255};
    assert(gray_image(&job,high,0,0,6,1,&(photo_source_t){small,2,1,8},NULL,false,false));
    static const unsigned expected[]={0,0,1,2,3,3};
    for(unsigned i=0;i<6;i++)assert(level(i,0)==expected[i]);
    puts("PASS diagonal coverage, sharp rules and text stems, area reduction and bilinear expansion");
}
static void packing(void)
{
    uint8_t book[]={0x50,0xfa,0x05,0xaf,0x05}; /* 0,5,10 / 15,5,0 / 15,10,5 */
    uint8_t bkg[]={0x05,0xa0,0xf5,0x00,0xfa,0x50};
    const unsigned want[]={0,1,2,3,1,0,3,2,1};
    jacket_source_t j={NULL,book,3,3,3,3};
    photo_source_t src={bkg,3,3,4};
    for(unsigned negative=0;negative<2;negative++)for(unsigned pass=0;pass<2;pass++){
        for(unsigned left=0;left<16;left++){
            reset();
            assert(gray_image(&job,high,left,797,3,3,pass?&src:NULL,pass?NULL:&j,true,negative));
            gray_finish(&job,high);
            for(unsigned i=0;i<9;i++)assert(level(left+i%3,797+i/3)==(negative?3-want[i]:want[i]));
            assert(level(left+3,798)==3 && (!left || level(left-1,798)==3));
        }
    }
    reset();
    assert(!gray_image(&job,high,478,0,3,3,&src,NULL,false,false));
    assert(!gray_image(&job,high,0,798,3,3,&src,NULL,false,false));
    assert(!gray_image(&job,high,0,0,0,0,&src,NULL,false,false));
    assert(!gray_image(&job,high,0,0,3,3,NULL,NULL,false,false));
    assert(gray_image(&job,high,477,797,3,3,&src,NULL,true,false));
    gray_finish(&job,high);
    assert(level(479,799)==1);
    puts("PASS packed rows, odd cover nibbles, negative, partial bytes and bounds");
}
static void carry(void)
{
    static uint8_t tone[180*16/2];
    uint8_t light[180];
    memset(light,41,sizeof light);
    for(unsigned y=0;y<16;y++)jacket_retain(tone,light,180,y);
    jacket_source_t j={NULL,tone,180,16,180,16};
    reset();
    assert(gray_image(&job,high,0,0,180,16,NULL,&j,false,false));
    for(unsigned y=0;y<16;y++)for(unsigned x=0;x<180;x++)assert(!level(x,y));
    /* Repeated smooth draws must be byte-identical. */
    uint32_t hi=0,lo=0;
    for(unsigned n=0;n<2;n++){
        reset();
        for(unsigned y=0;y<800;y++)for(unsigned x=0;x<480;x++)pixels[y*480+x]=(x*5+y*13)&255;
        photo_source_t p={pixels,480,800,8};
        assert(gray_image(&job,high,0,0,480,800,&p,NULL,true,false));
        gray_finish(&job,high);
        if(n){assert(hi==badge_crc32(high,sizeof high) && lo==badge_crc32(job.low,sizeof high));}
        hi=badge_crc32(high,sizeof high);lo=badge_crc32(job.low,sizeof high);
    }
    photo_errors_t errors;
    assert(photo_raster(ref,60,480,800,(photo_source_t){pixels,480,800,8},PRINT_DIFFUSE,&errors));
    assert(memcmp(ref,high,sizeof high));
    printf("PASS retained 4-bit field, deterministic full frame, %zu temporary bytes\n",sizeof job);
}
/* The real thumbnail writer carries sub-nibble brightness down a row.
 * Compare to the available light. Around the binary split it preserves
 * the line-art side of the threshold by design. */
static void cached_fields(void)
{
    enum { W=96,H=72 };
    static uint8_t light[W],tone[W*H/2];
    jacket_source_t j={NULL,tone,W,H,W,H};
    unsigned worst=0;
    for(unsigned v=0;v<256;v++){
        memset(light,v,W);
        for(unsigned y=0;y<H;y++)jacket_retain(tone,light,W,y);
        unsigned retained=v>119 && v<136?17*((v+8)/17):v;
        for(unsigned mode=0;mode<2;mode++){
            reset();
            assert(gray_image(&job,high,0,0,W,H,NULL,&j,mode,false));
            unsigned sum=0;
            for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
                unsigned k=level(x,y);
                assert(k>=retained/85 && k<=(retained+84)/85);
                if(!mode)assert(k==gray_step(retained));
                sum+=k*85;
            }
            if(mode){
                unsigned err=gray_gap(sum,retained*W*H);
                if(err>worst)worst=err;
            }
        }
    }
    assert(worst*2<=W*H);
    printf("PASS 256 cached fields, pure uniform, smooth max mean error %.3f / 255\n",
           (double)worst/(W*H));
}

/* Shared with web/tests/print.test.ts and android/tests/CardTest.java.
 * A full-screen BKG4 master with flat runs, slanted edges and transitions.
 * Compare both logical planes, before the panel's rotation and inversion. */
static void proofs(void)
{
    const uint32_t want[2][2]={{0xd57ce91au,0xeb0b1992u},{0xe5cf4f51u,0xee7c6920u}};
    memset(pixels,0,192000);
    for(unsigned y=0;y<800;y++)for(unsigned x=0;x<480;x++){
        unsigned k=((x*17+y*3+(x^y))&255u)>>4;
        pixels[(y*480+x)/2]|=(uint8_t)(k<<((x&1)?0:4));
    }
    photo_source_t p={pixels,480,800,4};
    for(unsigned mode=0;mode<2;mode++){
        reset();
        assert(gray_image(&job,high,0,0,480,800,&p,NULL,mode,false));
        gray_finish(&job,high);
        assert(badge_crc32(high,sizeof high)==want[mode][0]);
        assert(badge_crc32(job.low,sizeof high)==want[mode][1]);
    }
    puts("PASS BKG4 gray preview on the same master as Android and web");
}
static ink_gc16_t deep;
static unsigned tone16(unsigned x,unsigned y)
{
    unsigned i=y*GRAY_PITCH+x/8,mask=128u>>(x&7);
    return level(x,y)*4+2*!!(deep.fine[0][i]&mask)+!!(deep.fine[1][i]&mask);
}
static void temporal_raster(void)
{
    /* Native pixels: one ramp, shared bytes at every horizontal phase,
     * both ends of the last row, and an exact negative. */
    for(unsigned x=0;x<256;x++)pixels[x]=(uint8_t)x;
    for(unsigned left=0;left<8;left++)for(unsigned invert=0;invert<2;invert++){
        reset();job.extra=&deep;
        assert(gray_image(&job,high,left,799,256,1,&(photo_source_t){pixels,256,1,8},
                          NULL,true,invert));
        gray_finish(&job,high);
        for(unsigned x=0;x<480;x++){
            unsigned want=15;
            if(x>=left && x-left<256){
                want=(x-left+8)/17;
                if(invert)want=15-want;
            }
            assert(tone16(x,799)==want && tone16(x,798)==15);
        }
    }
    for(unsigned k=0;k<16;k++){
        uint8_t odd[5],p[6];
        memset(odd,17*k,sizeof odd);memset(p,17*k,sizeof p);
        for(unsigned book=0;book<2;book++){
            reset();job.extra=&deep;
            assert(gray_image(&job,high,477,797,3,3,
                book?NULL:&(photo_source_t){p,3,3,4},
                book?&(jacket_source_t){NULL,odd,3,3,3,3}:NULL,false,false));
            gray_finish(&job,high);
            for(unsigned i=0;i<9;i++)assert(tone16(477+i%3,797+i/3)==k);
            assert(tone16(476,797)==15 && tone16(479,796)==15);
        }
    }
    /* True 2x2 integration. Compare all 16 geometries in a single
     * source against a scalar count of covered quarters. Include
     * the two distinct packing conventions for the photo and cache. */
    uint8_t photo[32]={0},book[32]={0},a[16],b[16],c[16];
    for(unsigned i=0;i<16;i++){
        for(unsigned bit=0;bit<4;bit++){
            unsigned x=2*i+(bit&1u),y=bit>>1,j=y*32+x;
            bool on=i&(1u<<bit);
            pixels[j]=on?255:0;
            if(on){photo[j/2]|=15u<<((1-(j&1))*4);book[j/2]|=15u<<((j&1)*4);}
        }
    }
    gray_read(a,&(photo_source_t){pixels,32,2,8},NULL,16,1,0);
    gray_read(b,&(photo_source_t){photo,32,2,4},NULL,16,1,0);
    gray_read(c,NULL,&(jacket_source_t){NULL,book,32,2,16,1},16,1,0);
    reset();job.extra=&deep;
    assert(gray_image(&job,high,3,0,16,1,&(photo_source_t){pixels,32,2,8},NULL,false,false));
    for(unsigned y=75;y<112;y++)for(unsigned x=0;x<64;x++)gray_bit(high+60*y,x,x>y-64);
    memcpy(ref,high,sizeof ref);
    gray_finish(&job,high);
    for(unsigned i=0;i<16;i++){
        unsigned want=(255u*__builtin_popcount(i)+2)/4;
        assert(a[i]==want && b[i]==want && c[i]==want);
        assert(tone16(i+3,0)==(want+8)/17);
    }
    assert(!memcmp(ref,high,sizeof ref));
    for(unsigned y=76;y<111;y++){
        assert(tone16(y-64,y)==4 && tone16(y-63,y)==11);
        assert(!tone16(y-65,y) && tone16(y-62,y)==15);
    }
    /* A single dark or light rule cannot colour either adjacent pixel. */
    for(unsigned x=0;x<480;x++){
        reset();job.extra=&deep;pixels[0]=(uint8_t)(x%16*17);
        assert(gray_image(&job,high,x,400,1,1,&(photo_source_t){pixels,1,1,8},NULL,false,false));
        gray_finish(&job,high);
        assert(tone16(x,400)==x%16);
        if(x)assert(tone16(x-1,400)==15);
        if(x+1<480)assert(tone16(x+1,400)==15);
    }
    printf("PASS GC16 256 inputs, odd bytes, 480 placements, all 16 2x2 coverages, %zu bytes\n",
           sizeof(gray16_job_t));
}
int main(void)
{
    solids();geometry();packing();carry();cached_fields();proofs();temporal_raster();return 0;
}
