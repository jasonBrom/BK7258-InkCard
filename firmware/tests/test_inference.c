/* BSEC Sel_IAQ, genuine library and reference config, simulated BME690.
 * This verifies control, framing and inference, not classification accuracy. */
#include "inference.h"
#include "hp354.h"
#include "badge_core.h"
#include "storage.h"
#include "bsec_selectivity.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef CROSS_PACKAGE
#include "icm_test.h"
#endif

static uint8_t file[AI_OFFSET+AI_LIMIT+4];
#include "icl_test.inc"
static int size,mode,opens,stops,local_slot;
static int mounts,grouped,read_failures;
void storage_read_begin(void){assert(!grouped);grouped=1;mounts++;}
void storage_read_end(void){assert(grouped==1);grouped=0;}
static unsigned vec;

static unsigned step,meas;
static uint32_t clock_ms,due;
int storage_size(const char *name){if(!strcmp(name,"GASMODEL.BIN"))return local_slot==1?size:-1;if(!strcmp(name,"GASMODEL.OLD"))return local_slot==2?size:-1;assert(strcmp(name,"BOSCH.BIN")==0);return size;}
bool storage_read(const char *name,void *dst,unsigned len){
    assert(grouped);if(read_failures>0){read_failures--;return false;}
    assert(storage_size(name)==(int)len);memcpy(dst,file,len);return true;
}
static void seal(void){
    uint32_t crc=badge_crc32(file,(unsigned)size-4);
    for(int i=0;i<4;i++)file[size-4+i]=(uint8_t)(crc>>(8*i));
}
bool hp_sensor_open(uint32_t *sensor,uint32_t *session){
    if(mode==1)return false;
    opens++;*sensor=480502;*session=240028;step=0;meas=250;
    due=clock_ms+140*hp_multiplier[0];
    return true;
}
int hp_sensor_read(hp_sample_t p[3]){
    if(mode==2)return -1;
    if(mode==3 || !badge_due(clock_ms,due))return 0;
    unsigned index=step%10;
    /* Unseen field(s) or a timing hole between otherwise valid cycles. */
    if(mode==5 && step==10)meas++;
    meas+=hp_multiplier[index];
    p[0]=(hp_sample_t){.ms=clock_ms,.temp=2300,.rh=5200,.pa=101400,.ohms=130000+index*8200,
        .step=(uint8_t)index,.meas=(uint8_t)meas,.flags=176,.adc=511,.valid=mode!=4||index!=3};
    if(local_slot)p[0].ohms=icl_vector[vec][index];
    step++;
    due+=140*hp_multiplier[step%10];
    if(mode==6 && step==10)due+=420;
    return 1;
}
void hp_sensor_stop(void){stops++;}
static void make_file(int count){
    memset(file,0,sizeof file);
    size=sizeof file;
    memcpy(file,"ICM3",4);file[4]=(uint8_t)count;file[6]=AI_LIMIT&255;file[7]=AI_LIMIT>>8;
    for(int i=0;i<count;i++){file[8+32*i]='A'+i;}
    memcpy(file+AI_OFFSET,bsec_config_selectivity,sizeof bsec_config_selectivity);
    seal();
}
static void run(inference_t *r){
    clock_ms=0xfffff783u;
    assert(inference_start(r,clock_ms,true));
    for(int t=0;t<3200 && inference_active();t++){
        unsigned delay=inference_step(r,clock_ms);
        if(inference_active())assert(delay>=1 && delay<=140);
        clock_ms+=delay;
    }
    assert(!inference_active());
}
int main(void){
    setbuf(stdout,NULL);
    inference_t r;
    size=-2;assert(!inference_start(&r,1,true)&&r.state==AI_MISSING);
    size=sizeof file+1;assert(!inference_start(&r,1,true)&&r.state==AI_FORMAT);
    make_file(2);file[AI_OFFSET+9]^=1;
    assert(!inference_start(&r,1,true)&&r.state==AI_FORMAT);
    make_file(2);memset(file+8,'A',32);seal();
    assert(!inference_start(&r,1,true)&&r.state==AI_FORMAT);
    make_file(2);file[40]=file[8];seal();assert(!inference_start(&r,1,true)&&r.state==AI_FORMAT);
    make_file(2);memset(file+AI_OFFSET,0,AI_LIMIT);seal();
    assert(!inference_start(&r,1,true)&&r.state==AI_CONFIG);
    assert(!opens);
    make_file(2);mode=1;assert(!inference_start(&r,1,true)&&r.state==AI_SENSOR);
    mode=2;run(&r);assert(r.state==AI_SENSOR);
    mode=3;run(&r);assert(r.state==AI_INCOMPLETE);
    mode=4;run(&r);assert(r.state==AI_INCOMPLETE);
    mode=0;assert(inference_start(&r,clock_ms,true));inference_stop(&r,AI_CANCEL);assert(!inference_active()&&r.state==AI_CANCEL);
    for(unsigned count=2;count<=4;count++){
        make_file(count);
#ifdef CROSS_PACKAGE
        assert(icm_test[4]>=2 && icm_test[4]<=4);
        if(count==icm_test[4]){
            assert(sizeof icm_test==sizeof file);
            memcpy(file,icm_test,sizeof file);
            printf("External ICM3 package, %u labels, CRC32=%08lX\n",count,(unsigned long)badge_crc32(file,sizeof file-4));
            assert(!memcmp(file+AI_OFFSET,bsec_config_selectivity,sizeof bsec_config_selectivity));
        }
#endif
        run(&r);
        printf("channels=%u status=%u error=%d step=%u per mille=%u/%u/%u/%u\n",
            count,r.state,r.error,step,r.score[0],r.score[1],r.score[2],r.score[3]);
        assert(r.state==AI_OK&&r.count==count&&r.best<count&&step>=20&&r.votes>=2&&r.usable>=2&&step%10==0);
        for(unsigned k=0;k<count;k++)assert(!strcmp(r.name[k],(const char*)(file+8+32*k)));
        unsigned sum=0;
        for(unsigned k=0;k<count;k++)sum+=r.score[k];
        assert(sum>=995 && sum<=1005 && stops==opens+1);
    }
#ifdef CROSS_PACKAGE
    puts("PASS Studio BOSCH.BIN -> C decoder -> BSEC reference configuration");
#endif
    size=-1;run(&r);
    assert(r.reference && r.state==AI_OK && r.count==2 && r.best==1 && r.votes==2 && r.complete==2);
    for(mode=5;mode<=6;mode++){
        run(&r);
        printf("boundary case=%u state=%u complete=%u votes=%u step=%u\n",mode,r.state,r.complete,r.votes,step);
        assert(r.state==AI_OK && r.votes==2 && r.complete==3 && step==30);
    }
    mode=0;
    /* Two labelled software-only clusters and an out-of-set fixture.
     * Classification here checks protocol parity, never field accuracy. */
    size=sizeof icl_test;memcpy(file,icl_test,sizeof icl_test);
    uint32_t id=0;
    assert(inference_probe(file,(unsigned)size,&id) && id==badge_crc32(file,(unsigned)size-4));
    for(unsigned k=0;k<sizeof icl_test;k++){
        file[k]^=1;assert(!inference_probe(file,(unsigned)size,&id));file[k]^=1;
    }
    file[136]=file[137]=file[138]=file[139]=0;seal();
    assert(!inference_probe(file,(unsigned)size,&id));
    memcpy(file,icl_test,sizeof icl_test);
    for(local_slot=1;local_slot<=2;local_slot++){
        for(vec=0;vec<84;vec++){
            mode=0;run(&r);
            assert(r.local && !r.reference && r.count==2 && r.id==id);
            if(vec<56)assert(r.state==AI_OK && r.complete==2 && r.votes==2 && r.best==(vec/28));
            else assert(r.state==AI_NO_RESULT && r.votes==0 && r.complete==5);
        }
    }
    local_slot=1;vec=28;mode=5;run(&r);
    assert(r.state==AI_OK && r.complete==3 && r.best==1);
    local_slot=0;size=-1;mode=0;
    puts("PASS ICL1 Windows package, 168 synthetic foreground decisions incl. 56 abstentions, interrupted votes and 356 damaged bytes");
    inference_t c={0};
    for(int m=0;m<4;m++){
        mode=m;
        c=(inference_t){.profile501=true,.capture_goal=10,.capture_tag=2};
        clock_ms=UINT32_MAX-12000;
        bool active=inference_collect(&c,clock_ms);
        assert(active==(m!=1));
        if(active)assert(hp_temperature[0]==210 && hp_multiplier[0]==24 && hp_multiplier[9]==24);
        while(inference_active()){
            unsigned dt=inference_step(&c,clock_ms);clock_ms+=dt?dt:1;
        }
        if(m==0)assert(c.complete==10&&c.state==AI_CAPTURED&&c.capture_ms==268800);
        if(m==3)assert(c.state==AI_INCOMPLETE);
        assert(hp_temperature[0]==320&&hp_multiplier[0]==5&&hp_temperature[8]==320);
    }
    mode=0;
    for(int goal=1;goal<=60;goal+=59){
        c=(inference_t){.profile501=true,.capture_goal=goal,.capture_tag=0};
        assert(inference_collect(&c,clock_ms));
        while(inference_active()){unsigned dt=inference_step(&c,clock_ms);clock_ms+=dt?dt:1;}
        assert(c.complete==goal && c.state==AI_CAPTURED && hp_temperature[0]==320);
    }
    puts("PASS LAN HP501 unlabelled 1 and 60 cycles with restore");
    c=(inference_t){.profile501=true,.capture_goal=61,.capture_tag=1};
    assert(!inference_collect(&c,clock_ms));
    mode=0;c=(inference_t){.profile501=true,.capture_goal=10,.capture_tag=3};
    assert(inference_collect(&c,clock_ms));inference_stop(&c,AI_CANCEL);
    assert(hp_temperature[0]==320&&hp_multiplier[0]==5&&hp_temperature[8]==320);
    puts("PASS HP501 10 sweeps, timer wrap, faults, timeout, cancel, restore 354");
    c=(inference_t){0};
    assert(!inference_collect(&c,clock_ms));
    c.capture_goal=61;assert(!inference_collect(&c,clock_ms));
    c.capture_goal=1;c.capture_tag=4;assert(!inference_collect(&c,clock_ms));
    mode=1;c.capture_tag=0;assert(!inference_collect(&c,clock_ms));
    for(int m=0;m<5;m++)if(m!=1){
        mode=m;
        c=(inference_t){.capture_goal=m?2:60,.capture_tag=3};
        clock_ms=UINT32_MAX-8000;
        assert(inference_collect(&c,clock_ms));
        unsigned emitted=0;
        while(inference_active()){
            unsigned wait=inference_step(&c,clock_ms);
            clock_ms+=wait?wait:1;
            if(c.complete!=emitted){
                const hp_wire_t *raw=inference_record();
                assert(c.complete==emitted+1 && raw->crc==badge_crc32(raw->rows,sizeof raw->rows));
                for(int k=0;k<10;k++)assert(raw->rows[k][17]==k && raw->rows[k][19]==3);
                emitted++;
            }
        }
        if(!m)assert(c.state==AI_CAPTURED && c.complete==60 && !c.rejected && emitted==60);
        else if(m==2)assert(c.state==AI_SENSOR && emitted==0);
        else assert(c.state==AI_INCOMPLETE && !emitted && (m!=4 || c.rejected>0));
    }
    mode=0;
    for(int short_run=0;short_run<=1;short_run++){
        c=(inference_t){.capture_goal=short_run?AI_SHORT_CHECK:AI_HALF_HOUR};
        clock_ms=UINT32_MAX-8000;
        assert(inference_collect(&c,clock_ms));
        while(inference_active()){
            unsigned wait=inference_step(&c,clock_ms);
            clock_ms+=wait?wait:1;
        }
        unsigned limit=short_run?45000:1800000;
        assert(c.state==AI_CAPTURED && c.complete==(short_run?4:166));
        assert(c.capture_ms>=limit && c.capture_ms<limit+35);
    }
    puts("PASS T1 45 s and 1800 s stop, 4 and 166 complete cycles, no partial tail");
    puts("PASS 60 consecutive HP-354 cycles, original CRC, no classifier votes, sensor fault, missed data and timeout");
    puts("PASS reference fallback, repeated agreement and rejected incomplete sweeps");
    puts("PASS BSEC 3.3 Sel_IAQ, HP-354, synthetic readings, wrap, CRC, labels, invalid blob, sensor, timeout and abort");
    return 0;
}
