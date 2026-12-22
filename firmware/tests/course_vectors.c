/* Exercise the actual firmware loader and time-based motion, no device I/O. */
#include "trail.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
static uint8_t file_data[TRAIL_FILE];
bool storage_read(const char *file,void *buf,unsigned length)
{
    assert(!strcmp(file,"TRAIL.HOP") && length==TRAIL_FILE);
    memcpy(buf,file_data,length);return true;
}
static void emit(const trail_t *g,unsigned now,unsigned paint)
{
    printf("%u,%u,%d,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
        now,paint,g->x,g->step,g->score,g->metres,g->jump,g->subpixel,g->paused,
        g->over,g->frames,g->next,g->last,trail_rock(g),trail_lift(g),(g->metres/24u)&1u);
}
int main(int argc,char **argv)
{
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");
    assert(f && fread(file_data,1,TRAIL_FILE,f)==TRAIL_FILE && fgetc(f)==EOF);
    fclose(f);
    trail_t g={0};trail_load(&g,true);
    assert(g.external && g.art && !memcmp(g.pattern,file_data+12,TRAIL_STEPS));
    const unsigned intervals[]={12,16,17,27,35,15,14,18,95,15,16,19,46,23,18,17,121};
    for(unsigned k=0;k<2;k++){
        uint32_t now=k?UINT32_MAX-500u:10u;
        trail_begin(&g,now,true);
        for(unsigned i=0;i<30000 && !g.over && g.score<101;i++){
            now+=intervals[i%(sizeof intervals/sizeof intervals[0])];
            if(i==9 || i==23){
                g.paused=!g.paused;g.next=now+300u;g.last=g.next-32;
            }
            if(k && !g.paused && !g.jump && g.x>122 && g.x<=167){
                g.last=now;g.next=now+1u;
                trail_jump(&g);
            }
            unsigned paint=trail_tick(&g,now);
            emit(&g,now,paint);
        }
        assert(k?g.score==101 && !g.over:g.score==0 && g.over);
    }
    trail_release(&g);
    for(unsigned i=0;i<TRAIL_FILE;i+=97){
        file_data[i]^=1;
        assert(!trail_check(file_data,TRAIL_FILE));
        file_data[i]^=1;
    }
    return 0;
}
