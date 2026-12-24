/* Property tests and optional specimen sheet. Uses production cache, glyph
 * selection, fitting and blitter, including the direct and clipped cases. */
#include "ui_fixtures.h"
#include "../project/ap/ui.c"
static uint8_t page[BADGE_FB_SIZE];
static void specimen(unsigned y,int size,const char *sample,bool prose)
{
    reading_body=prose;
    text_box(10,(int)y+size/2,sample,size,0,true,460);
    reading_body=false;
}
static void gutter(const uint8_t *tile,unsigned n)
{
    unsigned pitch=(n+7)/8;
    unsigned tail=(1u<<(8*pitch-n+1))-1;
    for(unsigned x=0;x<pitch;x++)assert(!tile[x] && !tile[(n-1)*pitch+x]);
    for(unsigned i=0;i<n;i++)assert(!(tile[i*pitch]&128) && !(tile[i*pitch+pitch-1]&tail));
}
static void place(uint8_t *tile,unsigned n,unsigned x,unsigned y)
{
    tile[y*((n+7)/8)+x/8]|=128u>>(x%8);
}
int main(void)
{
    static const unsigned sources[]={24,32,36};
    /* A stem of given thickness moved anywhere across a cell must retain
     * its weight. Also guard the decoder's blank border and tail bytes. */
    unsigned cases=0;
    for(unsigned i=0;i<COUNT(sources);i++){
        unsigned src=sources[i];
        for(unsigned dst=20;dst<=64;dst+=2){
            for(unsigned thick=1;thick<=4;thick++){
                for(unsigned k=1;k+thick<src;k++){
                    uint8_t tile[180]={0},fit[514];
                    unsigned expected=(thick*dst+src/2)/src;
                    if(!expected)expected=1;
                    for(unsigned j=k;j<k+thick;j++)
                        for(unsigned t=2;t+2<src;t++)place(tile,src,j,t);
                    unsigned bytes=dst*((dst+7)/8);
                    memset(fit,0xe7,sizeof fit);
                    ink_stem_fit(fit+1,tile,src,dst);
                    assert(fit[0]==0xe7 && fit[bytes+1]==0xe7);
                    gutter(fit+1,dst);
                    unsigned count=0,pitch=(dst+7)/8;
                    for(unsigned b=0;b<pitch;b++)
                        count+=__builtin_popcount(fit[1+dst/2*pitch+b]);
                    assert(count==expected);
                    cases++;
                }
            }
        }
    }
    uint8_t fit[512];
    for(unsigned n=0;n<INK_GLYPH_COUNT;n++){
        const uint8_t *p=face_tile(n,24);
        for(unsigned dst=20;dst<=36;dst+=2){
            ink_stem_fit(fit,p,24,dst);
            gutter(fit,dst);
            unsigned before=0,after=0;
            for(unsigned j=0;j<72;j++)before|=p[j];
            for(unsigned j=0;j<dst*((dst+7)/8);j++)after|=fit[j];
            assert(!!before==!!after);
        }
    }
    fb=page;memset(page,255,sizeof page);
    specimen(14,32,"山岚  /  阅读排版",false);
    specimen(62,20,"温度  23.6 °C    湿度  51.2 %",false);
    specimen(92,22,"空气质量  电子书  设备管理",false);
    specimen(124,24,"估算海拔  123.4 m  晴",false);
    specimen(162,28,"阅读排版  书籍信息",false);
    for(unsigned i=0;i<9;i++)specimen(224+46*i,20+2*i,"春风过后，山里传来鸟鸣。",true);
    specimen(653,36,"山脚的钟响了，风吹过",true);
    specimen(705,36,"站台上的“下一班车”。",true);
    specimen(761,22,"20  22  24  26  28  30  32  34  36 px",true);
    const char *dir=getenv("INK_FRAMES");
    if(dir && *dir){
        char path[512];snprintf(path,sizeof path,"%s/mi-stems.raw",dir);
        FILE *f=fopen(path,"wb");
        assert(f && fwrite(page,1,sizeof page,f)==sizeof page && !fclose(f));
    }
    printf("PASS %u stem translations, %u glyphs at nine reading sizes and native frame\n",cases,INK_GLYPH_COUNT);
    return 0;
}
