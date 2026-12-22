#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "ink_wrap.h"
/* 408 px per line. ASCII advances half a cell. Up to four bytes per glyph.
 * Keep text in volatile PSRAM only. No audio or transcript goes to storage. */
enum { REPLY_LINES=14, REPLY_PAGES=24, REPLY_WIDTH=34, REPLY_BYTES=2*REPLY_WIDTH+1 };
typedef struct {
    unsigned lines,used,cols;
    bool clipped,newline;
    char row[REPLY_LINES*REPLY_PAGES][REPLY_BYTES];
} reply_text_t;
/* Reserve a single line when a transcript is absent. At page boundaries
 * the top heading doubles as the answer label. */
static inline unsigned reply_start_row(unsigned spoken){
    unsigned n=spoken?spoken:1;
    return n+(n%REPLY_LINES!=0);
}
static inline unsigned reply_combined_pages(unsigned spoken,unsigned lines){
    return lines?(reply_start_row(spoken)+lines+REPLY_LINES-1)/REPLY_LINES:0;
}
static inline unsigned reply_pages(const reply_text_t *r){
    return r?(r->lines+REPLY_LINES-1)/REPLY_LINES:0;
}
static inline void reply_append(reply_text_t*r,const char*s){
    if(!r||!s||r->clipped)return;
    while(*s){
        unsigned lead=(uint8_t)*s,n=1;
        if(lead=='\n'||lead=='\r'){r->newline=true;s++;continue;}
        if(lead<32){s++;continue;}
        if(lead>=240)n=4;
        else if(lead>=224)n=3;
        else if(lead>=192)n=2;
        bool bad=lead>=128&&(lead<194||lead>244);
        for(unsigned j=1;j<n;j++)if(((uint8_t)s[j]&192)!=128){bad=true;break;}
        if(bad){s++;continue;}
        if(n>=3){
            uint8_t b=(uint8_t)s[1];
            if((lead==224&&b<160)||(lead==237&&b>=160)||(lead==240&&b<144)||
               (lead==244&&b>=144)){s+=n;continue;}
        }
        if(n>1){
            unsigned u=ink_scalar((const uint8_t*)s);
            if(ink_break(u)){r->newline=true;s+=n;continue;}
            if(ink_ignorable(u)){s+=n;continue;}
        }
        const uint8_t *input=(const uint8_t *)s;
        uint8_t composed[3];
        unsigned append=n;
        if((lead==0xcc || lead==0xcd) && r->used && r->lines && !r->newline){
            /* A tone mark can arrive in the next WebSocket fragment.
             * Retreat just one code point, then wrap the wider cell. */
            uint8_t *prev=(uint8_t *)r->row[r->lines-1];
            unsigned i=r->used-1u;
            while(i && (prev[i]&192u)==128u)i--;
            unsigned cp=ink_combine(ink_scalar(prev+i),ink_scalar(input));
            if(cp){
                r->cols-=prev[i]<128?1u:2u;r->used=i;prev[i]=0;
                append=ink_emit_bmp(composed,cp);input=composed;
            }
        }
        unsigned width=append==1?1:2;
        if(lead==' '&&(!r->cols||r->newline||r->cols>=REPLY_WIDTH)) {s++;continue;}
        if(!r->lines||r->newline||r->cols+width>REPLY_WIDTH){
            if(r->lines==REPLY_LINES*REPLY_PAGES){
                r->clipped=true;return;
            }
            unsigned carry=0,cols=0;
            if(r->lines && !r->newline){
                char *prev=r->row[r->lines-1];
                carry=ink_wrap_suffix((const uint8_t*)prev,r->used,input,&cols);
                if(carry){
                    memcpy(r->row[r->lines],prev+r->used-carry,carry);
                    prev[r->used-carry]=0;
                }
            }
            r->newline=false;r->lines++;r->used=carry;r->cols=cols;
        }
        char *p=r->row[r->lines-1];
        memcpy(p+r->used,input,append);s+=n;r->used+=append;r->cols+=width;
        p[r->used]=0;
    }
}
