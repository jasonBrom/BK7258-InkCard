#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

/* Native strikes take precedence. At intermediate sizes, scale the
 * centres and widths of complete runs, so identical two-pixel stems do
 * not alternate between one and three pixels just because of phase.
 * The source and destination include an unpainted one-pixel gutter. */
static inline void ink_stem_line(const uint8_t *src,unsigned from,unsigned to,
                                  unsigned line,bool vertical,uint8_t *dst)
{
    const unsigned a=(from+7)/8,b=(to+7)/8;
    unsigned l[18],w[18],k=0,used=0,start=0;
    for(unsigned i=1;i<from;i++){
        unsigned x=vertical?line:i,y=vertical?i:line;
        if(src[y*(vertical?b:a)+(x>>3)]&(128u>>(x&7))){
            if(!start)start=i;
        }else if(start){
            unsigned n=((i-start)*to+from/2)/from;
            if(!n)n=1;
            /* Position doubled centres first so that shrinking a run
             * for a crowded counter never changes the anchor. */
            l[k]=(start+i)*to;
            w[k++]=n;used+=n;
            start=0;
        }
    }
    if(!k)return;
    unsigned gap=2*k-1<=to-2?1:0;
    used+=gap*(k-1);
    while(used>to-2){
        unsigned widest=0;
        for(unsigned i=1;i<k;i++)if(w[i]>w[widest])widest=i;
        if(w[widest]==1)return;
        w[widest]--;used--;
    }
    unsigned next=1;
    for(unsigned i=0;i<k;i++){
        unsigned target=(l[i]+from>w[i]*from)?(l[i]+from-w[i]*from)/(2*from):0;
        if(target<next)target=next;
        if(target>to-1-used)target=to-1-used;
        for(unsigned j=target;j<target+w[i];j++){
            unsigned x=vertical?line:j,y=vertical?j:line;
            dst[y*b+(x>>3)]|=(uint8_t)(128u>>(x&7));
        }
        next=target+w[i]+gap;
        if(i+1<k)used-=w[i]+gap;
    }
}
static inline void ink_stem_fit(uint8_t *dst,const uint8_t *src,unsigned from,unsigned to)
{
    /* 36x36 maximum strike. The two passes are completely independent
     * of frame position and of neighbouring glyphs. */
    uint8_t work[36*8];
    unsigned step=(to+7)/8;
    memset(work,0,step*from);
    memset(dst,0,step*to);
    for(unsigned j=1;j+1<from;j++)ink_stem_line(src,from,to,j,false,work);
    for(unsigned i=1;i+1<to;i++)ink_stem_line(work,from,to,i,true,dst);
}
