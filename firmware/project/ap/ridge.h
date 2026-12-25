/* Four lanes, one move per event. Numbers are 2^v, 0 is an empty cell.
 * The only per-game input comes from a validated IGP2 board. No timers,
 * file writes, dynamic allocation or direct display calls. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum { RIDGE_UP, RIDGE_RIGHT, RIDGE_DOWN, RIDGE_LEFT };
enum { RIDGE_PLAY, RIDGE_WON, RIDGE_BLOCKED, RIDGE_PICK };
typedef struct {
    uint32_t seed,score;
    uint16_t moves;
    uint8_t tile[16],state,spawn;
} ridge_board_t;

static inline bool ridge_valid(const uint8_t *p)
{
    if(p[8]!=4 || p[9]!=4 || !p[10] || p[10]>8 || p[11]!=1 || p[12]>30)return false;
    for(unsigned i=16u+p[12];i<48;i++)if(p[i])return false;
    for(unsigned i=0;i<p[10];i++){
        const uint8_t *room=p+48+i*20;
        unsigned occupied=0;
        for(unsigned j=0;j<16;j++){
            if(room[j]>9)return false;
            occupied+=room[j]!=0;
        }
        if(!occupied || occupied==16 || room[16]>99 || room[17] || room[18] || room[19])return false;
    }
    for(unsigned i=48+20u*p[10];i<256;i++)if(p[i])return false;
    return true;
}
static inline void ridge_init(ridge_board_t *b,const uint8_t *room,uint32_t seed)
{
    *b=(ridge_board_t){.seed=seed?seed:413u,.spawn=16};
    memcpy(b->tile,room,16);
}
static inline uint32_t ridge_random(uint32_t s)
{
    s^=s<<13;s^=s>>17;return s^(s<<5);
}
static inline uint8_t ridge_next(uint32_t seed){return seed%5u==0?2:1;}
static inline unsigned ridge_index(unsigned dir,unsigned lane,unsigned i)
{
    switch(dir){
    case RIDGE_UP:return lane+4*i;
    case RIDGE_RIGHT:return 4*lane+3-i;
    case RIDGE_DOWN:return lane+12-4*i;
    default:return 4*lane+i;
    }
}
static inline unsigned ridge_status(const uint8_t p[16])
{
    bool open=false;
    for(unsigned i=0;i<16;i++){
        if(p[i]==10)return RIDGE_WON;
        if(!p[i] || (i%4u!=3 && p[i]==p[i+1]) || (i<12 && p[i]==p[i+4]))open=true;
    }
    return open?RIDGE_PLAY:RIDGE_BLOCKED;
}
/* An arriving tile can only use the trailing edge of a lane that moved.
 * Two equal pairs may join at once. A result never joins again this turn. */
static inline bool ridge_slide(ridge_board_t *b,unsigned dir)
{
    if(b->state!=RIDGE_PLAY || dir>RIDGE_LEFT)return false;
    uint8_t gates[4];
    unsigned count=0;
    for(unsigned lane=0;lane<4;lane++){
        uint8_t line[4]={0};
        unsigned n=0,sealed=0;
        for(unsigned i=0;i<4;i++){
            uint8_t x=b->tile[ridge_index(dir,lane,i)];
            if(!x)continue;
            if(n>sealed && line[n-1]==x){
                line[n-1]++;
                b->score+=1u<<line[n-1];
                sealed=n;
            }else line[n++]=x;
        }
        bool changed=false;
        for(unsigned i=0;i<4;i++){
            unsigned j=ridge_index(dir,lane,i);
            changed|=line[i]!=b->tile[j];
            b->tile[j]=line[i];
        }
        if(changed)gates[count++]=(uint8_t)ridge_index(dir,lane,3);
    }
    if(!count)return false;
    b->moves++;
    b->spawn=16;
    if(!memchr(b->tile,10,sizeof b->tile)){
        uint32_t r=ridge_random(b->seed);
        b->spawn=gates[r%count];
        b->tile[b->spawn]=ridge_next(b->seed);
        b->seed=ridge_random(r);
    }
    b->state=(uint8_t)ridge_status(b->tile);
    return true;
}
