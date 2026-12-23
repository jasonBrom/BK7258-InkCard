#include "badge_core.h"
#include "mi_micro.inc"
#include "ink_wrap.h"
#include "ink_pairs.inc"
unsigned ink_combine(unsigned base,unsigned accent)
{
    if(accent<0x300 || accent>=0x370 || base>0xffff)return 0;
    unsigned a=0,b=sizeof ink_pairs/sizeof *ink_pairs;
    while(a<b){
        unsigned i=(a+b)>>1;
        const uint16_t *p=ink_pairs[i];
        if(p[0]==base && p[1]==accent)return p[2];
        if(p[0]<base || (p[0]==base && p[1]<accent))a=i+1;
        else b=i;
    }
    return 0;
}
#include <string.h>

bool badge_due(uint32_t now,uint32_t deadline){return (int32_t)(now-deadline)>=0;}
#include "crc32_table.inc"
uint32_t badge_crc32(const void *data,size_t n){return badge_crc_extend(0,data,n);}
uint32_t badge_crc_extend(uint32_t prior,const void *data,size_t n)
{
    const uint8_t *p=data;
    uint32_t crc=~prior;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    /* Identical on-wire CRC to USB, TF, and the calibration slots.
     * Four independent table loads per aligned word, alias safe. */
    while(n && ((uintptr_t)p&3u)){
        crc=(crc>>8)^crc_slice[0][(crc^*p++)&255u];--n;
    }
    while(n>=4){
        uint32_t word;
        memcpy(&word,p,4);word^=crc;
        crc=crc_slice[3][word&255u]^crc_slice[2][(word>>8)&255u]^
            crc_slice[1][(word>>16)&255u]^crc_slice[0][word>>24];
        p+=4;n-=4;
    }
#endif
    while(n--)crc=(crc>>8)^crc_slice[0][(crc^*p++)&255u];
    return ~crc;
}
/* PCB1 battery sense: 560 kOhm / 150 kOhm divider. */
uint16_t badge_battery_mv(uint16_t pin){return (uint16_t)(((uint32_t)pin*710+75)/150);}
void badge_pixel(uint8_t *fb,int x,int y,bool black){
    if(x<0||x>=BADGE_W||y<0||y>=BADGE_H)return;
    size_t i=(size_t)y*(BADGE_W/8)+(unsigned)x/8;
    uint8_t mask=(uint8_t)(0x80u>>(x&7));
    if(black)fb[i]&=(uint8_t)~mask;else fb[i]|=mask;
}
void badge_rect(uint8_t *fb,int x,int y,int w,int h,bool black){
    if(w<=0 || h<=0 || x>=BADGE_W || y>=BADGE_H)return;
    if(x<0){w+=x;x=0;}
    if(y<0){h+=y;y=0;}
    if(w<=0 || h<=0)return;
    if(w>BADGE_W-x)w=BADGE_W-x;
    if(h>BADGE_H-y)h=BADGE_H-y;
    uint8_t *p=fb+y*(BADGE_W/8)+x/8;
    uint8_t value=black?0:255;
    if(!(x&7) && !(w&7)){
        if(w==BADGE_W){memset(p,value,(size_t)h*(BADGE_W/8));return;}
        for(int j=0;j<h;j++)memset(p+j*(BADGE_W/8),value,(unsigned)w/8);
        return;
    }
    int end=x+w-1,last=end/8-x/8;
    uint8_t left=(uint8_t)(255u>>(x&7)),right=(uint8_t)(255u<<(7-(end&7)));
    if(!last)left&=right;
    for(int j=0;j<h;j++){
        uint8_t *row=p+j*(BADGE_W/8);
        row[0]^=(uint8_t)((row[0]^value)&left);
        if(last){
            if(last>1)memset(row+1,value,(unsigned)last-1u);
            row[last]^=(uint8_t)((row[last]^value)&right);
        }
    }
}
void badge_text(uint8_t *fb,int x,int y,const char *s,unsigned scale){
    if(!scale||scale>16)return;
    for(;*s;s++,x+=8*(int)scale){
        unsigned c=(unsigned char)*s;if(c>127)c='?';
        for(int j=0;j<8;j++)for(int i=0;i<8;i++)
            if(mi_micro[c*8+j] & (1u<<i))badge_rect(fb,x+i*scale,y+j*scale,scale,scale,true);
    }
}
