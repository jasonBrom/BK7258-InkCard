/* Execute product inference with recorded autonomous HP-354 FIFO data and
 * the real BSEC library. Replay speed is virtual; sensor timestamps are not. */
#include "inference.h"
#include "hp354.h"
#include "badge_core.h"
#include "storage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static hp_sample_t rows[5*77+20];
static unsigned count,pos;
static uint32_t now;
void storage_read_begin(void){assert(0);}
void storage_read_end(void){assert(0);}
int storage_size(const char *s){(void)s;assert(0);return -1;}
bool storage_read(const char *s,void *d,unsigned n){(void)s;(void)d;(void)n;assert(0);return false;}
bool hp_sensor_open(uint32_t *s,uint32_t *t){*s=*t=1;return true;}
void hp_sensor_stop(void){}
int hp_sensor_read(hp_sample_t p[3])
{
    unsigned k=0;
    while(pos<count && k<3 && badge_due(now,rows[pos].ms))p[k++]=rows[pos++];
    return (int)k;
}
int main(void)
{
    unsigned batch;
    while(scanf("%u%u",&batch,&count)==2){
        assert(count<=sizeof(rows)/sizeof(rows[0]) && count);
        for(unsigned i=0;i<count;i++){
            int a[11];
            for(unsigned j=0;j<11;j++)assert(scanf("%d",&a[j])==1);
            rows[i]=(hp_sample_t){.ms=a[0],.step=a[1],.meas=a[2],.temp=a[3],
                .rh=a[4],.pa=a[5],.ohms=a[6],.adc=a[7],.range=a[8],.flags=a[9],.valid=a[10]};
        }
        now=0;pos=0;
        inference_t r={0};
        assert(inference_start(&r,0,false) && r.reference);
        for(unsigned i=0;inference_active() && i<3000;i++){
            unsigned wait=inference_step(&r,now);
            if(!inference_active())break;
            assert(wait && wait<=140);
            now+=wait;
            if(now>rows[count-1].ms+100u){inference_stop(&r,AI_NO_RESULT);break;}
        }
        assert(!inference_active());
        if(r.state==AI_OK)assert(r.usable>=2 && r.votes>=2 && r.complete>=2 && r.best<2);
        printf("%u,%u,%u,%u,%u,%u,%u,%d,%d\n",batch,r.state,now,r.complete,r.rejected,r.usable,r.votes,
            r.state==AI_OK?(int)r.best:-1,r.error);
    }
    return 0;
}
