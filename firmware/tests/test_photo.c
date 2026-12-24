/* Compare exact output across the three clients, exercise the packed
 * source, in-place thumbnail shrink and all four diffusion boundaries. */
#include "photo_raster.h"
#include "badge_core.h"
#include "ink_assets.inc"
#include "ink_unpack.h"
#include "frame_presets.inc"
#include <assert.h>
#include <stdio.h>

static photo_errors_t errors;
static uint8_t pixels[480*800],tprint[48002],compact[48000],packed[PHOTO_PACKED];

static void test_downsample(void)
{
    uint8_t row[434];
    for(unsigned depth=1;depth<=8;depth=depth==1?4:depth*2){
        photo_source_t src={pixels,480,800,depth};
        for(unsigned w=384;w<=432;w+=48){
            unsigned h=w*5/3;
            for(unsigned y=0;y<h;y++){
                memset(row,0x73,sizeof row);
                print_panel_row(row+1,src,y,w==432?9:4);
                for(unsigned x=0;x<w;x++)assert(row[1+x]==photo_area(src,x,y,w,h));
                assert(row[0]==0x73 && row[w+1]==0x73);
            }
        }
    }
    puts("PASS 1/4/8 bpp 10:9 + 5:4 reduction identical to 1,670,400 area samples");
}
static void test_prints(void)
{
    const uint8_t *master[]={pic_orbital,pic_uplink};
    unsigned bytes[]={sizeof pic_orbital,sizeof pic_uplink};
    const unsigned dims[5][2]={{432,720},{384,640},{192,320},{176,293},{160,267}};
    unsigned seen=0;
    for(unsigned i=0;i<sizeof prints/sizeof *prints;i++){
        unsigned w=prints[i].w,h=prints[i].h,id=prints[i].id,slot=0;
        while(slot<5 && (w!=dims[slot][0] || h!=dims[slot][1]))slot++;
        assert(id<2 && slot<5 && !(seen&(1u<<(id*5+slot))));
        seen|=1u<<(id*5+slot);
        assert(ink_unpack_strip(pixels,60,800,master[id],bytes[id]));
        assert(photo_raster(compact,w/8,w,h,(photo_source_t){pixels,480,800,1},PRINT_DIFFUSE,&errors));
        memset(tprint,0x5a,sizeof tprint);
        assert(!ink_unpack_bitmap(tprint+1,w/8-1,w/8,h,prints[i].bits,prints[i].bytes));
        assert(ink_unpack_bitmap(tprint+1,w/8,w/8,h,prints[i].bits,prints[i].bytes));
        assert(tprint[0]==0x5a && tprint[1+w/8*h]==0x5a);
        assert(!memcmp(tprint+1,compact,w/8*h));
    }
    assert(seen==0x3ff);
    puts("PASS 10 bundled prints identical to the on-card area filter and diffusion");
}

/* Optional host output for the four-way documentation proof. Linux / WSL.
 * The default test invocation stays completely file-independent. */
static int proof(void)
{
    if(fread(packed,1,sizeof packed,stdin)!=sizeof packed||fgetc(stdin)!=EOF||
       ferror(stdin)||!photo_packed_valid(packed,sizeof packed))return 2;
    photo_source_t src={packed+16,480,800,4};
    for(unsigned mode=PRINT_DIFFUSE;mode<PRINT_COUNT;mode++){
        if(!photo_raster(compact,60,480,800,src,mode,&errors)||
           fwrite(compact,1,sizeof compact,stdout)!=sizeof compact)return 3;
    }
    return fflush(stdout)?3:0;
}

int main(int argc,char **argv)
{
    if(argc==2&&!strcmp(argv[1],"--proof"))return proof();
    if(argc!=1)return 1;
    test_prints();
    const uint8_t head[]={'B','K','G','4',224,1,32,3};
    memcpy(packed,head,8);
    packed[12]=PRINT_DIFFUSE;
    for(unsigned y=0;y<800;y++)for(unsigned x=0;x<480;x++){
        unsigned pos=y*480+x,v=((x*17+y*3+(x^y))%256u)/16;
        packed[16+pos/2]|=v<<((1-pos%2)*4);
        pixels[pos]=(uint8_t)(v*17);
    }
    test_downsample();
    uint32_t crc=badge_crc32(packed+12,PHOTO_PACKED-12);
    for(unsigned j=0;j<4;j++)packed[j+8]=crc>>(8*j);
    assert(photo_packed_valid(packed,PHOTO_PACKED));
    assert(!photo_packed_valid(packed,PHOTO_PACKED-1));
    for(unsigned i=0;i<20;i++){
        packed[i]^=128;assert(!photo_packed_valid(packed,PHOTO_PACKED));packed[i]^=128;
    }
    photo_source_t src={packed+16,480,800,4};
    uint32_t checks[5]={0};
    for(unsigned mode=PRINT_DIFFUSE;mode<PRINT_COUNT;mode++){
        memset(tprint,0xa5,sizeof tprint);
        assert(photo_raster(tprint+1,60,480,800,src,mode,&errors));
        assert(tprint[0]==0xa5 && tprint[48001]==0xa5);
        assert(photo_raster(compact,60,480,800,(photo_source_t){pixels,480,800,8},mode,&errors));
        assert(!memcmp(tprint+1,compact,48000));
        static const uint32_t target[]={0,0xb6dc47fbu,0x7a2529c3u,0x87d0bfbeu,0xda4a5161u};
        checks[mode]=badge_crc32(compact,48000);
        assert(checks[mode]==target[mode]);
        printf("mode %u %08lx\n",mode,(unsigned long)checks[mode]);
        for(unsigned i=1;i<mode;i++)assert(checks[i]!=checks[mode]);
        photo_source_t mono={compact,480,800,1};
        assert(photo_raster(tprint+1,39,312,520,mono,mode,&errors));
        assert(photo_raster(compact,39,312,520,mono,mode,&errors));
        assert(!memcmp(tprint+1,compact,39*520));
        const uint8_t edge[]={0,255,0,255};
        assert(photo_raster(compact,1,1,4,(photo_source_t){edge,1,4,8},mode,&errors));
        for(unsigned j=0;j<4;j++)assert(compact[j]==(j&1?255:127));
    }
    assert(!photo_raster(compact,60,481,800,src,1,&errors));
    assert(!photo_raster(compact,59,480,800,src,1,&errors));
    assert(!photo_raster(compact,60,480,800,src,1,NULL));
    assert(!photo_raster(compact,60,480,800,src,0,NULL));
    assert(!photo_raster(compact,60,480,800,src,PRINT_COUNT,NULL));
    puts("PASS packed luminance CRC, four print methods, 1px boundaries, in-place area resizing");
    return 0;
}
