/* Relative CPU timing only. The real SPI + panel timings are separate. */
#include "ui_fixtures.h"
#include <time.h>
#include <stdint.h>
static uint8_t frame[BADGE_FB_SIZE];
static model_t m;
static const char *name[]={"air","mixed homes","book","jump","air/book"};
int main(void)
{
    m.mv=3840;m.status=1;m.photo_count=2;m.now=80000;
    m.env=(reading_t){true,GAS_VALID,2150,5770,101455,48640};
    m.air=(env_report_t){.serial=7,.env=m.env,.q={.valid=true,.enabled=true,.accuracy=2,
        .stabilized=true,.run_in=true,.iaq10=1400,.tvoc_ppb=727,.tvoc_accuracy=2,.tvoc=true}};
    m.sulfur_attempt=m.sulfur_valid=true;m.sulfur_score=84;
    book_open();
    trail_load(&m.trail,false);trail_begin(&m.trail,0,true);
    for(int k=0;k<5;k++){
        const int n=k==3?3000:700;
        uint32_t check=0;
        clock_t begin=clock();
        for(int i=0;i<n;i++){
            m.page=k==0?ENV_PAGE:k==1?(i%7):k==2?BOOK_PAGE:k==3?GAME_PAGE:(i%2?ENV_PAGE:BOOK_PAGE);
            m.view=k==3?PLAY:k==2?READING:ROOT;
            if(k==0)m.air.q.iaq10=50+(i*71)%4420;
            if(k==2){
                if(book_page()==book_total())book_turn_deferred(-2000);
                else book_turn_deferred(1);
            }
            if(k==3){m.trail.jump=(i*23)%900;m.trail.x=435-(i%110)*4;m.trail.frames++;}
            ui_render(frame,&m);
            check+=frame[(i*197)%sizeof frame];
        }
        printf("%-13s %8.2f us/render %u %08x\n",name[k],
            1e6*(clock()-begin)/CLOCKS_PER_SEC/n,check,(unsigned)badge_crc32(frame,sizeof frame));
    }
    book_close();
}
