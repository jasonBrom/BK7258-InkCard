/* The panel oracle in test_display.c knows the requested target and a
 * physical step count. It never reads the optimized progress buffers. */
#define main display_standalone
#include "test_display.c"
#undef main
static const unsigned ordinary=EPD_BURST,run=EPD_PHASE|EPD_PLAY|EPD_RAPID|EPD_BURST;
static unsigned deliberate,turns,settle_only;
static uint32_t rnd=0xcaee1214u;
static unsigned random32(void){return rnd=rnd*1664525u+1013904223u;}
static unsigned policy(unsigned n){return run|((n-1u)<<EPD_GEAR_SHIFT);}
static void send_expect(unsigned f,unsigned pulses,int continuation)
{
    unsigned prev=activations;
    assert(epd_present(fb,f));
    assert(prev+1==activations);
    assert(epd_last_rapid()==!!pulses);
    if(pulses)assert(last_units==pulses && (mode==0xcc || mode==0x0c));
    if(continuation>=0)assert(epd_last_continuation()==!!continuation);
    if(epd_last_continuation())settle_only++;
    if(pulses)turns++;
    compare();
    tick+=17;
}
static void quiet_expect(unsigned f)
{
    unsigned prev=activations;
    assert(epd_present(fb,f));
    assert(prev==activations && !epd_last_rapid() && !epd_last_continuation());
    assert(!epd_motion_pending());
}
static void zero(void)
{
    memset(fb,0xff,sizeof fb);
    send_expect(ordinary|EPD_CLEAN,0,0);
    assert(mode==0xf7 && !epd_motion_pending() && !last_phases);
}
static void settle(unsigned n)
{
    for(unsigned k=1;k<n;k++){
        assert(epd_motion_pending());
        send_expect(policy(n)|EPD_SPRITES,ink_units(n),1);
    }
    quiet_expect(policy(n)|EPD_SPRITES);
}
static void allocation(void)
{
    phase_denied=true;zero();
    for(int i=0;i<4;i++){
        fb[400*60]^=2;
        send_expect(policy(4),9,0);
        assert(!epd_motion_pending());
    }
    phase_denied=false;zero();
}
/* Every 16-target history, both initial colours, every gear. Compare
 * with independently clipped signed integers. Drain the last target. */
static void pressure(void)
{
    enum { DEPTH=16 };
    for(unsigned n=2;n<=4;n++)for(unsigned start=0;start<2;start++)
      for(unsigned batch=0;batch<(1u<<DEPTH)/32;batch++){
        int net[32]={0};unsigned count[32]={0};
        uint32_t target=start?UINT32_MAX:0u,l=0,h=0;
        ink_sum_t sum={0};
        for(unsigned k=0;k<DEPTH+n;k++){
            uint32_t bits=0,drive=0,low=0,high=0;
            for(unsigned j=0;j<32;j++){
                unsigned goal=k<DEPTH?((batch*32+j)>>k)&1u:start;
                if(goal)bits|=1u<<j;
                if(goal!=((target>>j)&1u))count[j]=n;
                if(count[j]){
                    drive|=1u<<j;
                    net[j]+=goal?1:-1;count[j]--;
                    assert(net[j]>=-(int)n && net[j]<=(int)n);
                    if(net[j]==(int)n || net[j]==-(int)n)count[j]=0;
                }
                if(count[j]&1u)low|=1u<<j;
                if(count[j]&2u)high|=1u<<j;
                deliberate++;
            }
            uint32_t observed=ink_walk(n,bits^target,bits,&l,&h,&sum);
            assert(observed==drive && l==low && h==high);
            for(unsigned j=0;j<32;j++){
                unsigned q=(sum.a>>j&1u)|((sum.b>>j&1u)<<1)|((sum.c>>j&1u)<<2);
                assert(q==((unsigned)net[j]&7u));
            }
            target=bits;
        }
        assert(!l && !h);
    }
    assert(ink_rounds(0)==1 && ink_rounds(4)==1 && !ink_units(1));
    assert(sizeof(ink_phase_t)==240000u);
}
static void transitions(unsigned n)
{
    const unsigned f=policy(n),u=ink_units(n),a=376u*60u+17u,b=548u*60u+18u;
    assert(n*u<=16u && n*u>=15u);
    for(unsigned forward=1;forward<=n;forward++){
        zero();fb[a]^=1;fb[b]^=128;
        send_expect(f,u,0);
        for(unsigned k=1;k<forward;k++)send_expect(f|EPD_SPRITES,u,1);
        fb[a]^=1;fb[b]^=128;
        send_expect(f|EPD_SPRITES,u,0);
        for(unsigned k=1;k<n;k++)send_expect(f|EPD_SPRITES,u,1);
        quiet_expect(f|EPD_SPRITES);
    }
    /* Both ends of the score/voltage area change exactly once. A
     * following sprite-only frame must finish those pixels as well. */
    zero();fb[0]^=1;fb[sizeof fb-1]^=64;fb[a]^=8;
    send_expect(f,u,0);settle(n);
    fb[b]^=17;
    send_expect(f|EPD_SPRITES,u,0);
    send_expect(ordinary,0,0);assert(mode==0xf7 && !epd_motion_pending());
    fb[b]^=63;send_expect(f,u,0);
    epd_service(tick+300,false);
    assert(!epd_motion_pending());
    send_expect(f,0,0);assert(mode==0xf7);
    fb[a]^=8;send_expect(f,u,0);skip_busy=true;
    assert(!epd_present(fb,f));
    skip_busy=false;assert(!epd_motion_pending() && !epd_last_rapid());
    send_expect(f,0,0);assert(mode==0xf7);
    fb[b]^=4;send_expect(f,u,0);fail_area=true;
    assert(!epd_present(fb,f|EPD_SPRITES));
    fail_area=false;
    assert(!epd_motion_pending() && !power);
    send_expect(f,0,0);assert(mode==0xf7);
    fb[b]^=64;send_expect(f,u,0);
    send_expect(policy(n==4?3:4),0,0);assert(mode==0xf7 && !epd_motion_pending());
    zero();
    for(unsigned k=0;k<170;k++){
        bool whole=k%29==0;
        for(unsigned i=0;i<15;++i){
            unsigned x=random32()%(whole?BADGE_FB_SIZE:60*173);
            fb[x+(whole?0:60*376)]^=(uint8_t)(1u<<(random32()>>29));
        }
        swap=(random32()>>20)&1;
        send_expect(f|(whole?0:EPD_SPRITES),u,0);
    }
    settle(n);
    send_expect(ordinary,0,0);assert(mode==0xf7);
}
static void archived_scenes(const char *path)
{
    static uint8_t data[54*342];
    for(unsigned n=2;n<=4;n++){
        FILE *in=fopen(path,"rb");assert(in);
        unsigned active=0,drained=0;
        uint64_t pc=matched_steps,hc=held_steps,rc=reverse_steps,bytes=0;
        for(unsigned i=0;i<512;i++){
            if(i%128==0)zero();
            assert(fread(data,1,sizeof data,in)==sizeof data);
            for(unsigned y=0;y<342;y++)memcpy(fb+60*(234+y)+3,data+54*y,54);
            swap=(i%5)<3;payload=0;
            if(i%128==0){send_expect(ordinary|EPD_CLEAN,0,0);continue;}
            send_expect(policy(n)|EPD_SPRITES,ink_units(n),0);
            active++;bytes+=payload;
            if(i%128==127){
                while(epd_motion_pending()){
                    send_expect(policy(n)|EPD_SPRITES,ink_units(n),1);
                    assert(++drained<=4*(n-1));
                }
                quiet_expect(policy(n));
            }
        }
        assert(fgetc(in)==EOF && !ferror(in));fclose(in);
        assert(matched_steps>pc && held_steps>hc && reverse_steps>rc);
        printf("PASS 512 scene frames, %u steps x %u units, %u changing, %u tail, %llu driven, %llu held, %llu reversed early, %llu SPI data bytes on changing frames\n",
           n,ink_units(n),active,drained,(unsigned long long)(matched_steps-pc),
           (unsigned long long)(held_steps-hc),(unsigned long long)(reverse_steps-rc),(unsigned long long)bytes);
    }
}
int main(int argc,char **argv)
{
    no_cache=false;tick=UINT32_MAX-854;pressure();allocation();
    for(unsigned i=0;i<2;i++){
        delayed=swap=i;
        for(unsigned n=2;n<=4;n++)transitions(n);
    }
    assert(deliberate==7471104 && held_steps>0 && reverse_steps>0 && !in_flight);
    printf("PASS %u scalar steps; %u activations (%u continuation only); RAM swaps, partial reversals, HUD, duplicate, allocation, idle, BUSY, SPI faults and timer wrap\n",deliberate,turns,settle_only);
    if(argc==2)archived_scenes(argv[1]);
    return 0;
}
