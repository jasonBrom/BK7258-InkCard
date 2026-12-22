/* Host-only trace. The emitted masks are the actual 24h XOR 26h in
 * the mock controller, not an interpolation or optical simulation. */
#define main display_standalone
#include "test_display.c"
#undef main
#include "ui_fixtures.h"
enum { W=432,H=192, ROW=W/8, COUNT=64 };
static uint8_t expected[COUNT][H*ROW];
static void emit(FILE *out,unsigned gear,unsigned i,const trail_t *g,int fire)
{
    uint8_t target[H*ROW]={0},pulse[H*ROW]={0};
    for(unsigned y=376;y<376+H;y++)for(unsigned x=24;x<24+W;x++){
        unsigned off=(y-376)*ROW+(x-24)/8,mask=128u>>(x%8u);
        unsigned a=479-x,b=(799-y)/8,bit=128u>>((799-y)%8);
        if(ram[0][a][b]&bit)target[off]|=mask;
        if(fire && ((ram[0][a][b]^ram[1][a][b])&bit))pulse[off]|=mask;
        assert((target[off]&mask)==(fb[y*60+x/8]&mask));
    }
    if(!gear)memcpy(expected[i],target,sizeof target);
    else assert(!memcmp(expected[i],target,sizeof target));
    assert(fprintf(out,"%u %u %d %d %u %u %u %u %u\n",gear,i,g->x,trail_lift(g),
        g->score,fire?last_units:0,epd_last_continuation(),epd_motion_pending(),payload)>0);
    assert(fwrite(target,1,sizeof target,out)==sizeof target);
    assert(fwrite(pulse,1,sizeof pulse,out)==sizeof pulse);
}
int main(int argc,char **argv)
{
    assert(argc==2);
    FILE *out=fopen(argv[1],"wb");assert(out);
    no_cache=false;swap=false;
    for(unsigned gear=0;gear<4;gear++){
        model_t m={.page=GAME_PAGE,.view=PLAY,.mv=3920,.status=1};
        trail_t *g=&m.trail;
        trail_begin(g,0,true);
        g->gear=gear;g->x=328;g->pattern[0]=2;
        unsigned clock=350;
        for(unsigned i=0;i<COUNT;i++){
            if(i>0 && i<=60){
                if(!g->jump && g->x<=171 && g->x>=120)trail_jump(g);
                assert(trail_tick(g,clock) && !g->over);
                clock+=32;
            }
            ui_render(fb,&m);
            unsigned flags=EPD_BURST|(i?(EPD_PLAY|EPD_RAPID|EPD_PHASE|(gear<<EPD_GEAR_SHIFT)
                |(ui_sprite_frame()?EPD_SPRITES:0)):EPD_CLEAN);
            payload=0;
            unsigned prev=activations;
            assert(epd_present(fb,flags));compare();
            int fire=epd_last_rapid();
            assert(fire==(i && i<=60+gear));
            assert(activations==prev+(i?fire:1));
            if(!i)assert(mode==0xf7);
            if(fire)assert(last_units==(gear?ink_units(gear+1):14u));
            assert(epd_last_continuation()==(i>60 && fire));
            emit(out,gear,i,g,fire);
            tick+=32;
        }
        assert(!epd_motion_pending() && g->score==1 && g->jump==0);
    }
    assert(!fclose(out));
    puts("PASS 4 gears, same 64 frames including a held landing, real renderer, SPI masks extracted from both controller planes");
    return 0;
}
