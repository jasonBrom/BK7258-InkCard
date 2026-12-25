/* IGP1 runs short binary cell rules. IGP2 selects a bounded numeric engine.
 * Both formats describe data, never a native executable. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "badge_core.h"

#include "ridge.h"
enum { IGP_BYTES=256, IGP_SLOTS=16, IGP_LEVELS=8, IGP_RULES=16, IGP_NAME=30 };
enum { CELL_FLIP=1, CELL_LIGHT, CELL_CLEAR, CELL_SKIP_DARK, CELL_SKIP_LIT, CELL_SWAP };
typedef struct {
    uint8_t image[IGP_BYTES];
    uint32_t cells;
    unsigned cursor, level, moves;
    bool solved;
    ridge_board_t ridge,previous;
    bool undo;
} game_vm_t;

typedef struct {
    game_vm_t vm;
    char name[IGP_SLOTS][IGP_NAME+1];
    uint8_t slot[IGP_SLOTS], count, invalid;
} game_library_t;

static inline uint32_t igp_get(const uint8_t *p)
{
    return p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
static inline bool igp_name_ok(const uint8_t *p,unsigned len)
{
    /* Limit titles to printable ASCII or 3-byte CJK. No controls, bidi,
     * combining marks, unterminated UTF-8 or rich text on a menu line. */
    if(!len || len>IGP_NAME)return false;
    for(unsigned i=0;i<len;){
        unsigned a=p[i++];
        if(a>=33 && a<127)continue;
        if(a==32 && i>1 && i<len)continue;
        if(a<0xe4 || a>0xe9 || i+2>len)return false;
        unsigned b=p[i++],c=p[i++];
        if((b&192)!=128 || (c&192)!=128)return false;
        unsigned cp=((a&15)<<12)|((b&63)<<6)|(c&63);
        if(cp<0x4e00 || cp>0x9fff)return false;
    }
    return true;
}
static inline bool igp_check(const uint8_t *p,unsigned n)
{
    if(!p || n!=IGP_BYTES || memcmp(p,"IGP",3) || (p[3]!='1' && p[3]!='2') ||
       badge_crc32(p+8,IGP_BYTES-8)!=igp_get(p+4))return false;
    unsigned w=p[8],h=p[9];
    if(w<2 || h<2 || w>5 || h>5 || !p[10] || p[10]>IGP_LEVELS ||
       !p[11] || p[11]>IGP_RULES || !igp_name_ok(p+16,p[12]) || p[13] || p[14] || p[15])return false;
    if(p[3]=='2')return ridge_valid(p);
    uint32_t limit=1u<<(w*h);
    for(unsigned i=0;i<p[10];i++){
        const uint8_t *q=p+48+i*12;
        if(igp_get(q)>=limit || igp_get(q+4)>=limit || igp_get(q)==igp_get(q+4) ||
           q[8]>=w*h || q[9] || q[10] || q[11])return false;
    }
    for(unsigned i=0;i<p[11];i++){
        const uint8_t *q=p+144+i*4;
        if(!q[0] || q[0]>CELL_SWAP || (int8_t)q[1]<-4 || (int8_t)q[1]>4 ||
           (int8_t)q[2]<-4 || (int8_t)q[2]>4)return false;
        if(q[0]==CELL_SKIP_DARK || q[0]==CELL_SKIP_LIT){
            if(!q[3] || q[3]>p[11]-i-1)return false;
        }else if(q[3])return false;
    }
    return true;
}
static inline void igp_level(game_vm_t *v,unsigned k)
{
    v->level=k%v->image[10];
    if(v->image[3]=='2'){
        ridge_init(&v->ridge,v->image+48+v->level*20,413);
        v->ridge.state=RIDGE_PICK;v->undo=false;
        return;
    }
    const uint8_t *p=v->image+48+v->level*12;
    v->cells=igp_get(p);v->cursor=p[8];v->moves=0;v->solved=false;
}
static inline bool igp_load(game_vm_t *v,const uint8_t *image,unsigned n)
{
    if(!igp_check(image,n))return false;
    memcpy(v->image,image,IGP_BYTES);
    igp_level(v,0);
    return true;
}
static inline void igp_press(game_vm_t *v,int dir)
{
    const uint8_t *p=v->image;
    if(p[3]!='1')return;
    int w=p[8],h=p[9],size=w*h;
    if(!size)return;
    if(v->solved){if(!dir)igp_level(v,v->level+1);return;}
    if(dir){v->cursor=(v->cursor+(dir>0?1:size-1))%size;return;}
    int x=v->cursor%w,y=v->cursor/w;
    for(unsigned i=0;i<p[11];i++){
        const uint8_t *q=p+144+i*4;
        int a=x+(int8_t)q[1],b=y+(int8_t)q[2];
        bool inside=a>=0 && a<w && b>=0 && b<h;
        uint32_t bit=inside?1u<<(b*w+a):0,here=1u<<v->cursor;
        bool lit=(v->cells&bit)!=0;
        switch(q[0]){
        case CELL_FLIP:v->cells^=bit;break;
        case CELL_LIGHT:v->cells|=bit;break;
        case CELL_CLEAR:v->cells&=~bit;break;
        case CELL_SKIP_DARK:if(!lit)i+=q[3];break;
        case CELL_SKIP_LIT:if(lit)i+=q[3];break;
        case CELL_SWAP:if(inside && lit!=!!(v->cells&here))v->cells^=bit|here;break;
        }
    }
    if(v->moves<9999)v->moves++;
    v->solved=v->cells==igp_get(p+52+12*v->level);
}
