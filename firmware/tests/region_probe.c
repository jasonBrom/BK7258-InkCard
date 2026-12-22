/* Only for the MPS2-AN505 instruction-counting comparison.
 * SPI and GPIO are mocks. SysTick counts here are not BK7258 cycles.
 * The separate SSD1677 RAM model checks every displayed pixel. */
#include <stdint.h>
#include <stdio.h>
#include "trial.c"
static const uint8_t pool[] __attribute__((aligned(4)))={
#include "input.inc"
};
/* A bytewise XOR delta and a zero reference give exactly the same
 * dirty pixels as a pair of original frames. */
static const uint8_t clear[48000] __attribute__((aligned(4)))={0};
static volatile uint32_t *const systick=(volatile uint32_t*)0xE000E010u;
static volatile unsigned sum;

int bk_spi_write_bytes_async(spi_id_t id,const void *v,uint32_t n)
{
    const uint8_t *p=v;
    __asm volatile(""::"r"(p),"r"(n):"memory");
    sum=sum*131+id+n+p[n/2];
    return BK_OK;
}
void board_output(unsigned pin,bool high){(void)pin;(void)high;}
int rtos_get_semaphore(beken_semaphore_t *s,unsigned ms){(void)s;(void)ms;return BK_OK;}
static unsigned count[16];
__attribute__((noinline)) static unsigned benchmark(const uint8_t* x,int i)
{
    area_t box[MAX_WINDOWS];
    band_t fresh[DIRTY_BANDS]={{0}};unsigned bytes=0;
    if(!(i&1))memset(previous,0,sizeof previous);
    unsigned n=changes(x,box,&bytes,i>=14,fresh);
    for(unsigned j=0;j<n;j++){
        area_t old=prior_box(box[j]);
        bytes+=old.w/8*old.h;
    }
    memcpy(previous,fresh,sizeof previous);
    sum=sum*131+bytes;
    return bytes;
}
int main(void)
{
    systick[1]=0xffffff;systick[2]=0;systick[0]=5;
    shown=(uint8_t*)(uintptr_t)clear;primed=true;
    uint32_t t[16]={0};
    for(int pass=0;pass<4;pass++){
        for(int i=0;i<16;i++){
            uint32_t a=systick[2];
            unsigned q=benchmark(pool+48000*i,i);
            uint32_t b=systick[2];
            count[i]=q;
            t[i]+=(a-b)&0xffffff;
        }
    }
    const area_t areas[]={{0,0,800,480},{0,2,800,474},{16,36,40,420},{16,43,32,140},
      {352,128,56,32},{96,258,40,61},{8,113,16,6},{776,479,24,1}};
    unsigned qtime[sizeof areas/sizeof *areas];
    for(unsigned i=0;i<sizeof areas/sizeof *areas;i++){
        uint32_t a=systick[2];
        if(!write_plane(0x24,pool+48000*i,areas[i]))return 2;
        qtime[i]=(a-systick[2])&0xffffff;
    }
    printf("pack:");
    for(unsigned i=0;i<sizeof areas/sizeof *areas;i++)printf(" %u",qtime[i]);
    puts("");
    printf("digest %lu ticks:",(unsigned long)sum);
    for(int i=0;i<16;i++)printf(" %lu",(unsigned long)t[i]/4);
    puts("");
    printf("bytes:");
    for(int i=0;i<16;i++)printf(" %u",count[i]);
    puts("");
    return 0;
}