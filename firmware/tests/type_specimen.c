/* Run the actual one-bit renderer with a fixed set of strings and dump
 * the CJK cells before compositing. See type_metrics.py for the layout.
 * The resulting raw page can be passed to tools/render-frames.mjs. */
#include "ui_fixtures.h"
#include <ui.c>  /* Fixed up by -I for each tree under test. */
#include <stdio.h>
static uint8_t raster[BADGE_FB_SIZE];
static void sample(FILE *f,unsigned c,int n)
{
    if(c<0x4e00 || c>0x9fff)return;
    for(int y=0;y<n;y++)memset(fb+60*y,0xff,8);
    letter(0,0,c,n,true);
    uint8_t h[4]={reading_body,n,c&0xff,c>>8};
    assert(fwrite(h,1,4,f)==4);
    for(int y=0;y<n;y++)assert(fwrite(fb+60*y,1,5,f)==5);
}
static void emit_row(int y,int size,const char *text,bool body)
{
    reading_body=body;
    text_box(10,y+size/2,text,size,0,true,460);
}
int main(int argc,char **argv){
    assert(argc==3);
    fb=raster;
    FILE *f=fopen(argv[1],"wb");assert(f);
    reading_body=true;
    for(int n=20;n<=36;n+=2)for(unsigned i=0;i<COUNT(prose_chars);i++)sample(f,prose_chars[i],n);
    reading_body=false;
    for(int n=20;n<=32;n+=2)if(n!=26 && n!=30)
        for(unsigned i=0;i<COUNT(label_chars);i++)sample(f,label_chars[i],n);
    assert(!fclose(f));
    memset(raster,0xff,sizeof raster);
    emit_row(25,32,"山岚   /   阅读排版",false);
    emit_row(84,20,"温度  23.6 °C    湿度  51.2 %",false);
    emit_row(126,22,"空气质量  电子书  设备管理",false);
    emit_row(165,24,"估算海拔  123.4 m  晴",false);
    emit_row(215,28,"阅读排版  书籍信息",false);
    for(int i=0;i<9;i++)emit_row(306+i*48,20+2*i,"春风过后，山里传来鸟鸣。",true);
    emit_row(758,20,"20   22   24   26   28   30   32   34   36 px",true);
    f=fopen(argv[2],"wb");assert(f);assert(fwrite(raster,1,sizeof raster,f)==sizeof raster);
    assert(!fclose(f));
}
