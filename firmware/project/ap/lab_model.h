#pragma once
/* ICL1 is InkCard's own classifier, never a BSEC configuration.
 * Data only: 4 x 32-byte label slots, 10 Q12 scales, 4 x 10 centers,
 * four radius limits, and CRC32. The reader accepts little endian bytes. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
enum { LAB_SIZE=356, LAB_MAX_DISTANCE=10*4095*4095 };
static inline uint32_t lab_u32(const uint8_t *p)
{
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static inline int32_t lab_q12(uint32_t a)
{
    if(!a)return 0;
    unsigned k=31u-(unsigned)__builtin_clz(a);
    uint64_t x=(uint64_t)a<<(31-k);
    int32_t result=(int32_t)(k<<12);
    for(int bit=11;bit>=0;--bit){
        x=(x*x)>>31;
        if(x>=(UINT64_C(1)<<32)){x>>=1;result|=1<<bit;}
    }
    return result;
}
static bool lab_valid_body(const uint8_t *b)
{
    if(memcmp(b,"ICL1",4) || b[4]<2 || b[4]>4 || b[5]!=10 || b[6]!=98 || b[7]!=1)return false;
    for(unsigned j=0;j<10;j++){
        uint32_t scale=lab_u32(b+136+4*j);
        if(scale<128 || scale>200000)return false;
    }
    for(unsigned i=0;i<4;i++){
        uint32_t limit=lab_u32(b+336+4*i);
        if(i<b[4]?(!limit || limit>LAB_MAX_DISTANCE):limit!=0)return false;
        for(unsigned j=0;j<10;j++){
            int32_t c=(int32_t)lab_u32(b+176+40*i+4*j);
            if(i<b[4]?(c< -120000 || c>120000):c!=0)return false;
        }
    }
    return true;
}
/* Match Go integer operations exactly, including signed rounding. */
static int lab_choose(const uint8_t *b,const uint32_t ohms[10])
{
    int32_t f[10],sum=0;
    for(unsigned j=0;j<10;j++){
        if(!ohms[j] || ohms[j]>110000000u)return -1;
        f[j]=lab_q12(ohms[j]);sum+=f[j];
    }
    for(unsigned j=0;j<10;j++)f[j]-=(sum+5)/10;
    uint32_t best=LAB_MAX_DISTANCE+1,next=best;
    int chosen=-1;
    for(unsigned i=0;i<b[4];i++){
        uint32_t d=0;
        for(unsigned j=0;j<10;j++){
            int32_t delta=f[j]-(int32_t)lab_u32(b+176+40*i+4*j);
            uint32_t u=(uint32_t)(delta<0?-delta:delta)*64u/lab_u32(b+136+4*j);
            if(u>4095)u=4095;
            d+=u*u;
        }
        if(d<best){next=best;best=d;chosen=(int)i;}
        else if(d<next)next=d;
    }
    if(chosen<0 || best>lab_u32(b+336+4*chosen) || best>=next || best*4u>next*3u)return -1;
    return chosen;
}
