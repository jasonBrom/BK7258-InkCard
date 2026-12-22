#pragma once
#include <stdint.h>

/* ICJ2 is optional. XOR each byte with the same column in the previous
 * scanline, then encode PackBits literal and repeat runs (no 0x80 NOP).
 * Use the ICJ1 allocation as the output limit. A non-beneficial stream
 * returns zero and the caller copies the original bytes over it. */
static inline uint8_t jacket_delta(const uint8_t *src,unsigned i,unsigned stride)
{
    return i<stride?src[i]:(uint8_t)(src[i]^src[i-stride]);
}
static inline unsigned jacket_pack(uint8_t *dst,const uint8_t *src,unsigned n,unsigned stride)
{
    if(!stride || stride>48u || n>stride*400u || n%stride)return 0;
    unsigned w=0,literals=0;
    for(unsigned i=0;i<n;){
        uint8_t value=jacket_delta(src,i,stride);
        unsigned run=1;
        while(run<128 && i+run<n && jacket_delta(src,i+run,stride)==value)run++;
        if(run>=3){
            if(w+2>=n)return 0;
            dst[w++]=(uint8_t)(257-run);
            dst[w++]=value;
            literals=0;
            i+=run;
        }else{
            if(!literals){
                if(w+2>=n)return 0;
                dst[w++]=0;
            }else if(w+1>=n)return 0;
            dst[w-literals-1]=(uint8_t)literals;
            dst[w++]=value;
            if(++literals==128)literals=0;
            i++;
        }
    }
    return w;
}
