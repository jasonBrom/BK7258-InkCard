/* Early 3.0 test algorithms, retained only for the headless Cortex-M33
 * comparison. The report uses identical UI frames for both versions.
 * Not compiled into the firmware. */
static unsigned arrange(const span_t *span,unsigned n,area_t *out,unsigned *bytes,unsigned limit)
{
    uint32_t cost[101];
    uint8_t from[101];
    cost[0]=0;
    /* For a pair of isolated changes avoid long slivers of white
     * pixels. There are at most two address changes per group here. */
    unsigned overhead=(n<=2 && INK_WINDOW_COST>48)?48:INK_WINDOW_COST;
    for(;;){
        for(unsigned end=1;end<=n;end++){
            unsigned bottom=span[end-1].index+1,lo=480,hi=0;
            cost[end]=UINT32_MAX;
            for(unsigned j=end;j;){
                const span_t *b=span+(--j);
                if(b->lo<lo)lo=b->lo;
                if(b->hi>hi)hi=b->hi;
                uint32_t frame=(bottom-b->index)*(hi-lo)+overhead;
                if(frame>cost[end])break;
                if(cost[j]+frame<=cost[end]){
                    cost[end]=cost[j]+frame;from[end]=(uint8_t)j;
                }
            }
        }
        unsigned count=0;
        for(unsigned e=n;e;e=from[e])count++;
        if(count<=limit){
            *bytes=cost[n]-count*overhead;
            if(*bytes+(count-1u)*INK_WINDOW_COST>=BADGE_FB_SIZE){
                *bytes=BADGE_FB_SIZE;return 0;
            }
            for(unsigned e=n;e;){
                unsigned a=from[e],last=span[e-1].index,lo=480,hi=0;
                for(unsigned j=a;j<e;j++){
                    if(span[j].lo<lo)lo=span[j].lo;
                    if(span[j].hi>hi)hi=span[j].hi;
                }
                *out++=(area_t){792-last*8,480-hi,(last+1-span[a].index)*8,hi-lo};
                e=a;
            }
            return count;
        }
        overhead*=2;
    }
}
// -- region --
static band_t scan_rows(const uint8_t *next,unsigned i,unsigned x0,unsigned x1)
{
    /* Native RAM X is byte-addressed. Native RAM Y can start and end on
     * any gate line. Resolve both horizontal edges to the exact changed
     * bit inside the first/last source byte, particularly for small text. */
    unsigned lo=x1*8u,hi=0;
    for(unsigned row=0;row<8;row++){
        unsigned base=(i*8+row)*60;
        const uint8_t *a=shown+base,*b=next+base;
        if(!memcmp(a+x0,b+x0,x1-x0))continue;
        unsigned x=x0;
        while(a[x]==b[x])x++;
        unsigned first=x*8u+((unsigned)__builtin_clz((unsigned)(a[x]^b[x]))-24u);
        if(first<lo)lo=first;
        x=x1-1u;
        while(a[x]==b[x])x--;
        unsigned last=(x+1u)*8u-(unsigned)__builtin_ctz((unsigned)(a[x]^b[x]));
        if(last>hi)hi=last;
        if(lo==x0*8u && hi==x1*8u)break;
    }
    return (band_t){(uint16_t)lo,(uint16_t)hi};
}

// -- region --
static uint64_t tile(const uint8_t *p)
{
    uint64_t z=0;
    for(unsigned i=0;i<8;i++)z=(z<<8)|p[-(int)i*60];
    uint64_t x=(z^(z>>7))&UINT64_C(0x00aa00aa00aa00aa);
    z^=x^(x<<7);
    x=(z^(z>>14))&UINT64_C(0x0000cccc0000cccc);
    z^=x^(x<<14);
    x=(z^(z>>28))&UINT64_C(0x00000000f0f0f0f0);
    return z^x^(x<<28);
}
static bool write_plane(uint8_t cmd,const uint8_t *pixels,area_t a)
{
    const uint8_t x0[]={a.x,a.x>>8},y0[]={a.y,a.y>>8};
    if(!command(0x4E,x0,2) || !command(0x4F,y0,2) || !command(cmd,NULL,0))return false;
    set_pin(PIN_EPD_DC,true);
    set_pin(PIN_EPD_CS,false);
    unsigned pitch=a.w/8,used=0;
    bool ok=true;
    unsigned end=a.y+a.h;
    for(unsigned y=a.y;y<end;){
        unsigned base=(799-a.x)*60+59-y/8;
        unsigned skip=y&7u;
        unsigned n=8u-skip;
        if(n>end-y)n=end-y;
        for(unsigned x=0;x<pitch;x++){
            uint64_t z=tile(pixels+base-x*480)>>(skip*8u);
            for(unsigned j=0;j<n;j++){
                tx[used+j*pitch+x]=(uint8_t)z;
                z>>=8;
            }
        }
        used+=pitch*n;
        y+=n;
        if(used+pitch*8>sizeof tx || y==end){
            if(!send(tx,used)){ok=false;break;}
            used=0;
        }
    }
    set_pin(PIN_EPD_CS,true);
    return ok;
}
