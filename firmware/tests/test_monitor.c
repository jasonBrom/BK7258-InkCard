/* Real worker, BSEC, raw/valid flags, manual ownership and USB snapshots.
 * Hardware, clocks and storage only are simulated. */
#include <os/os.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include "air_usb.h"
#include "badge_core.h"
static unsigned telemetry,maximum;
#ifdef OD_TELEMETRY_TEST
static unsigned extensions,packet_serial,packet_ms;
static FILE *stream;
#endif
static char output[256];
static void capture(const char *tag,const char *fmt,...)
{
    (void)tag;
    va_list args;va_start(args,fmt);
    int n=vsnprintf(output,sizeof output,fmt,args);
    va_end(args);
#ifdef OD_TELEMETRY_TEST
    if(!stream && getenv("INK_OD_STREAM")){stream=fopen(getenv("INK_OD_STREAM"),"wb");assert(stream);}
    if(stream)assert(fwrite(output,1,n,stream)==(size_t)n);
    if(!strncmp(output,"OD2=",4)){
        char *last=strrchr(output,',');assert(last && n>40 && n<224);
        assert(badge_crc32(output+4,(size_t)(last-output-4))==(uint32_t)strtoul(last+1,NULL,10));
        unsigned id,ms,valid,fast;
        assert(sscanf(output,"OD2=1,%u,%u,%u,%u,",&id,&ms,&valid,&fast)==4);
        assert(id==packet_serial && ms==packet_ms && fast<8 && valid==(fast!=0));
        unsigned commas=0;
        for(int i=0;i<n;i++)commas+=output[i]==',';
        assert(commas==23);
        ++extensions;assert(telemetry==extensions);return;
    }
    assert(sscanf(output,"AQ2=%u,%u,",&packet_serial,&packet_ms)==2);
#endif
    assert(n>50 && n<224 && !strncmp(output,"AQ2=",4));
    if((unsigned)n>maximum)maximum=n;
    char *last=strrchr(output,',');
    assert(last);
    unsigned crc=(unsigned)strtoul(last+1,NULL,10);
    assert(badge_crc32(output+4,(size_t)(last-output-4))==crc);
    unsigned commas=0;
    for(int i=0;i<n;i++)if(output[i]==',')++commas;
    assert(commas==37);
    ++telemetry;
}
#undef BK_LOGI
#define BK_LOGI capture
#define BK_LOGW(...) assert(0)
#ifdef EXPERIMENTAL_PRESSURE_ONLY
#include <monitor.c>
#else
#include "../project/ap/monitor.c"
#endif
static uint32_t t=0xfffff630u;
static int locked,critical;
static unsigned begins,finishes,cancels,writes;
static int mode;
unsigned rtos_get_time(void){return t;}
int rtos_init_mutex(beken_mutex_t *m){*m=(void*)m;return BK_OK;}
int rtos_lock_mutex(beken_mutex_t *m){assert(*m && !locked);locked=1;return BK_OK;}
int rtos_unlock_mutex(beken_mutex_t *m){assert(*m && locked);locked=0;return BK_OK;}
int rtos_init_semaphore(beken_semaphore_t *s,unsigned n){assert(n==1);*s=(void*)s;return BK_OK;}
int rtos_get_semaphore(beken_semaphore_t *s,unsigned n){(void)s;(void)n;assert(0);return 0;}
int rtos_set_semaphore(beken_semaphore_t *s){assert(*s);return 0;}
uint32_t rtos_enter_critical(void){assert(!critical);critical=1;return 17;}
void rtos_exit_critical(uint32_t f){assert(critical && f==17);critical=0;}
int rtos_create_thread(beken_thread_t *p,unsigned pr,const char *nm,void(*fp)(void*),unsigned sz,void *arg){
    assert(p==&sampler && pr==5 && !strcmp(nm,"ink_air") && fp==worker && sz>=8192 && !arg);return BK_OK;
}
int bk_get_env_enhance(const char *key,void *dst,int n){(void)key;(void)dst;(void)n;return -1;}
int bk_set_env_enhance(const char *key,const void *dst,int n){(void)key;(void)dst;(void)n;++writes;return -1;}
uint32_t sensors_identity(void){return 1234;}
static bool battery;
bool board_level(unsigned pin){assert(pin==PIN_USB_PRESENT_N);return battery;}
unsigned sensors_adc(void){return mode==1?1023:412;}
unsigned sensors_range(void){return 7;}
unsigned sensors_flags(void){return 176;}
unsigned sensors_index(void){return begins&255;}
void nose_sensor_cancel(void){assert(locked && converting);cancels++;}
bool sensors_lp_begin(const air_plan_t *p,uint32_t *ms)
{
    assert(!converting && !suspended && p->heater && p->temperature>0 && p->duration<=2850);
    begins++;*ms=p->duration+47;return mode!=2;
}
reading_t sensors_lp_finish(void)
{
    finishes++;
    reading_t r={true,GAS_VALID,2260,5721,101239,85000+finishes%130*750};
    if(mode==1){r.gas=GAS_EDGE;r.gas_ohm=0;}
    return r;
}
static unsigned tick(void)
{
    rtos_lock_mutex(&guard);unsigned wait=work(t);rtos_unlock_mutex(&guard);return wait;
}
static int32_t field(uint8_t *b,int i){int32_t val;memcpy(&val,b+4+i*4,4);return val;}
int main(void)
{
    assert(monitor_start() && monitor_enabled());
    env_report_t v;
    assert(!monitor_get(&v));
#ifdef INK_COLD_REFERENCE
    unsigned ready_at=0,good=0;
    for(unsigned cycle=0;cycle<=18;cycle++){
        if(cycle){
            monitor_pause();t+=54000u;monitor_resume_reference();
            assert(tick()==GAS_COOLDOWN_MS);
            t+=GAS_COOLDOWN_MS;
        }
        for(unsigned j=0;j<(cycle?72u:20u);j++){
            mode=cycle && !j?1:0;
            t+=tick();assert(converting);
            t+=tick();assert(monitor_get(&v) && !reset_pending);
            if(iaq_ready(&v.q)&&tvoc_ready(&v.q)){
                good++;
                if(!ready_at)ready_at=cycle;
            }
        }
        printf("cycle=%u IAQ-ready=%d TVOC-ready=%d qualified=%u\n",cycle,iaq_ready(&v.q),tvoc_ready(&v.q),good);
    }
    assert(good && iaq_ready(&v.q) && tvoc_ready(&v.q));
    printf("PASS cold start with artificial readings, 18 HP pauses of 54+30 s at 300 s intervals, first qualified cycle=%u\n",ready_at);
    return 0;
#endif
    unsigned wait=tick();
    assert(wait>2000 && converting);
    assert(!monitor_timing().samples && !locked);
    t+=wait;
    assert(!locked);
    wait=tick();assert(monitor_get(&v) && v.serial==1 && v.q.valid);
    assert(!iaq_ready(&v.q) && v.q.accuracy==0);
    t+=wait;wait=tick();assert(converting);
    monitor_pause();assert(cancels==1 && !monitor_get(&v) && tick()==BEKEN_NEVER_TIMEOUT);
    monitor_pause();assert(cancels==1);monitor_resume();
    assert(tick()==GAS_COOLDOWN_MS);
    t+=GAS_COOLDOWN_MS;
    for(int i=0;i<3600;i++){
        wait=tick();assert(converting);t+=wait;
        wait=tick();assert(!converting && monitor_get(&v) && (v.q.valid || (i<25 && v.recovering && !iaq_ready(&v.q))));
        assert(!v.q.control && !v.q.error);t+=wait;
    }
    assert(writes==1 && v.q.save_errors==1 && iaq_ready(&v.q));
    assert(v.study.present && v.study.fast.learn==100 && v.study.slow.learn==100);
    /* Preserve the same LP instance across timed HP heater changes. */
    for(int visit=0;visit<6;visit++){
        monitor_pause();assert(!monitor_get(&v));t+=45000;
        monitor_resume_reference();assert(!reset_pending);
        assert(tick()==GAS_COOLDOWN_MS);t+=GAS_COOLDOWN_MS;
        for(int j=0;j<75;j++){
            t+=tick();assert(converting);t+=tick();
            assert(monitor_get(&v) && (v.q.valid || (j<25 && v.recovering && !iaq_ready(&v.q))) && !reset_pending);
        }
        assert(iaq_ready(&v.q) && !v.recovering && v.filtered);
    }
    puts("PASS six interleaved reference slots retain LP learning");
    uint8_t data[192]={0};
    inference_t hp={.state=AI_OK,.count=2,.best=1,.complete=2,.votes=2};
    strcpy(hp.name[1],"Sample");hp.resistance[9]=32100;
    assert(!air_usb_poll(true,&hp));
    air_usb_reply(data,true);assert(data[0]=='A' && data[1]==0 && data[2]==2 && data[3]==1);
    assert(field(data,1) && field(data,9)==v.q.iaq10 && field(data,20)==AI_OK && field(data,25)==1);
    assert(field(data,37)==32100 && !strcmp((char*)data+156,"Sample"));
    data[1]=1;air_usb_reply(data,false);assert(data[1]==1 && !air_usb_poll(true,&hp));
    data[1]=1;air_usb_reply(data,true);assert(data[1]==0);
    assert(!air_usb_poll(false,&hp)); /* key/page race veto */
    assert(!air_usb_poll(true,&hp));
    data[1]=1;air_usb_reply(data,true);assert(data[1]==0);
    assert(air_usb_poll(true,&hp));data[1]=0;air_usb_reply(data,true);
    assert(field(data,0)==1 && field(data,20)==AI_WAIT && field(data,25)==-1);
    mode=1;t+=tick();t+=tick();assert(monitor_get(&v) && v.env.gas==GAS_EDGE && !v.q.valid);
    assert(v.q.temp_ok && v.q.hum_ok && !v.q.eco2 && !v.q.tvoc && !v.q.comp_ok);
    assert(!iaq_ready(&v.q) && v.odor.state==ODOR_WAIT);
    mode=2;
    for(int i=0;i<5;i++){t+=tick();assert(!converting && monitor_get(&v) && !v.q.valid);}
    assert(reset_pending);
    mode=0;t+=tick();t+=tick();assert(monitor_get(&v) && v.q.valid && !reset_pending);
    t+=8000;assert(!monitor_get(&v) && !v.serial && !v.env.valid && !v.q.valid);
    uint8_t check[192]={'A',6};
    assert(!air_usb_poll(true,&hp));
    air_usb_reply(check,true);assert(check[1]==2 && !air_usb_aux_begin(true));
    check[1]=6;memcpy(check+2,"AUX-ONCE-300",13);
    air_usb_reply(check,false);assert(check[1]==1 && !air_usb_aux_begin(true));
    check[1]=6;memcpy(check+2,"AUX-ONCE-300",13);
    air_usb_reply(check,true);assert(!check[1] && check[4]==AUX_QUEUED);
    check[1]=1;air_usb_reply(check,true);assert(check[1]==1);
    check[1]=5;memcpy(check+2,"TRAIL-ONE-SHOT",14);
    air_usb_reply(check,true);assert(check[1]==1 && !air_usb_demo(true));
    assert(air_usb_aux_begin(true) && !air_usb_aux_begin(true));
    check[1]=7;air_usb_reply(check,false);assert(!check[1]&&check[4]==AUX_RUNNING);
    assert(!air_usb_poll(true,&hp));check[1]=1;air_usb_reply(check,true);assert(check[1]==1);
    aux_result_t aux={.state=AUX_DONE,.samples=20,.mean_mg=1000};
    air_usb_aux_finish(&aux);check[1]=7;air_usb_reply(check,true);
    assert(!check[1] && !memcmp(check+4,&aux,sizeof aux));
    assert(!air_usb_poll(true,&hp));check[1]=6;memcpy(check+2,"AUX-ONCE-300",13);
    air_usb_reply(check,true);assert(check[1]==1&&!air_usb_aux_begin(true));
    puts("PASS silent aux inspection single use, busy, no overlap with batch or panel trial");
    uint8_t demo[192]={'A',5};
    assert(!air_usb_poll(true,&hp));
    air_usb_reply(demo,true);assert(demo[1]==2 && !air_usb_demo(true));
    demo[1]=5;memcpy(demo+2,"TRAIL-ONE-SHOT",14);
    air_usb_reply(demo,true);assert(!demo[1] && !air_usb_demo(false));
    demo[1]=5;memcpy(demo+2,"TRAIL-ONE-SHOT",14);
    air_usb_reply(demo,true);assert(!demo[1] && air_usb_demo(true) && !air_usb_demo(true));
    assert(!air_usb_poll(true,&hp));demo[1]=5;memcpy(demo+2,"TRAIL-ONE-SHOT",14);
    air_usb_reply(demo,true);assert(demo[1]==1 && !air_usb_demo(true));
    puts("PASS fixed local display demonstration, consent, key veto and single-use");
    /* USB capture request, two-part reads, cancellation and host loss.
     * Lease and request identity are independent of the status command. */
    uint8_t packet[192]={0};
    t=UINT32_MAX-5000;
    hp=(inference_t){0};assert(!air_usb_poll(true,&hp));
    for(unsigned i=0;i<4;i++){
        uint8_t invalid[192]={'A',2,i==0?0:i==1?61:51,i==2?4:0,i==3?0:17};
        air_usb_reply(invalid,true);assert(invalid[1]==2);
    }
    uint8_t request[192]={'A',2,4,3,17};
    air_usb_reply(request,true);assert(!request[1]&&request[188]==60);
    uint8_t again[192]={'A',2,4,3,18};
    air_usb_reply(again,true);assert(again[1]==1);
    assert(air_usb_poll(true,&hp));
    air_usb_setup(&hp);assert(hp.capture_goal==4&&hp.capture_tag==3&&air_usb_lease());
    hp.state=AI_ACTIVE;assert(!air_usb_poll(false,&hp));
    hp_wire_t wire={0};
    for(unsigned k=1;k<=4;k++){
        hp.complete=k;
        wire.completed=k+1;
        for(unsigned j=0;j<sizeof wire.rows;j++)((uint8_t*)wire.rows)[j]=(uint8_t)(k+j);
        wire.crc=badge_crc32(wire.rows,sizeof wire.rows);
        air_usb_record(&hp,&wire);
        air_usb_record(&hp,&wire);
        t+=11000u;
        assert(air_usb_lease());
        uint8_t joined[200];
        for(unsigned part=0;part<2;part++){
            uint8_t read[192]={'A',3,part,k,17};
            air_usb_reply(read,false);
            assert(!read[1] && read[2]==3 && read[3]==part && read[4]==17 && read[12]==AI_ACTIVE);
            assert(read[15]==k && read[16]==k && read[20]==k+1 && !read[21]);
            assert(!memcmp(read+24,&wire.crc,4));
            memcpy(joined+part*100,read+28,100);
        }
        assert(!memcmp(joined,wire.rows,sizeof joined));
    }
    uint8_t expired[192]={'A',3,0,1,17};air_usb_reply(expired,false);assert(expired[1]==4);
    uint8_t foreign[192]={'A',3,1,1,19};air_usb_reply(foreign,true);assert(foreign[1]==3);
    t+=18001u;assert(!air_usb_lease());
    uint8_t late[192]={'A',3,0,4,17};air_usb_reply(late,false);assert(!air_usb_lease());
    t+=60000u;uint8_t stale[192]={'A',3,0,4,17};air_usb_reply(stale,false);assert(stale[1]==3);
    assert(!air_usb_poll(true,&hp));packet[1]=2;packet[2]=1;packet[4]=27;
    air_usb_reply(packet,true);assert(!packet[1]);assert(air_usb_poll(true,&hp));
    assert(air_usb_lease());uint8_t stop[192]={'A',4,0,0,27};air_usb_reply(stop,false);
    assert(!stop[1] && !air_usb_lease());
    puts("PASS capture command, invalid/duplicate request, multipart CRC, ring overwrite, nonce, uint32 wrap, expiry and cancel");
    monitor_pause();t+=95001u;
    monitor_resume_reference();assert(reset_pending && !settling.before && !monitor_get(&v));
    puts("PASS climate-only handling for rejected gas and long-session cold restart");
    assert(!od_study.fast.n && !od_study.slow.have);
#ifdef OD_TELEMETRY_TEST
    assert(telemetry==extensions && extensions>3600);
    if(stream)fclose(stream);
    printf("PASS OD2 paired with AQ2: %u CRC and 23-field checks\n",extensions);
#endif
    /* Simulate a long paper interval with a conversion in flight. */
    t=due;wait=tick();assert(wait && converting);
    unsigned old_cancels=cancels;
    assert(monitor_paper(true) && !converting && cancels==old_cancels+1);
    assert(monitor_paper(true) && !monitor_get(&v) && tick()==BEKEN_NEVER_TIMEOUT);
    monitor_timing_t paused=monitor_timing();assert(!locked);
    t+=7200000u;
    assert(!monitor_paper(false) && !suspended && reset_pending && due==t && !settling.active);
    assert(!monitor_get(&v));wait=tick();assert(wait && converting);
    assert(monitor_timing().samples==paused.samples);
    t+=wait;wait=tick();assert(monitor_get(&v) && v.published==t && !v.recovering);
    /* Reproduce the field failure using the real BSEC library. The
     * foreground went missing for 10 s instead of a scheduled 3 s.
     * Late frames must never be labelled as calibrated. */
    battery=true;
    for(unsigned i=0;i<6;i++){
        t+=wait+7000u;t+=tick();wait=tick();
        assert(monitor_get(&v) && v.env.valid && v.env.gas==GAS_VALID);
        assert(v.q.control==AIR_TIMING_WARNING && !v.q.valid && !iaq_ready(&v.q));
    }
    monitor_timing_t missed=monitor_timing();
    assert(missed.battery_samples==6 && missed.battery_warnings==6 && missed.battery_max_late_ms==7000);
    /* The display can stay asleep through all of these independent
     * sensor deadlines without blocking the sampler or erasing state. */
    for(unsigned i=0;i<600;i++){
        t+=wait;t+=tick();wait=tick();
        assert(monitor_get(&v) && !v.q.control && v.q.valid);
    }
    assert(iaq_ready(&v.q) && monitor_timing().battery_samples==606);
    assert(monitor_timing().battery_warnings==6 && !locked);
    puts("PASS BSEC 100 reproduced for six late cycles, then 600 punctual battery samples with IAQ recovery");
    battery=false;
    assert(monitor_paper(true));monitor_pause();
    assert(!monitor_paper(false) && suspended && reset_pending);
    monitor_resume();assert(tick()==GAS_COOLDOWN_MS);
    puts("PASS paper idle: heater released, no synthetic samples, 2 h wake and exclusive HP ownership");
    assert(!locked && !critical);
    printf("PASS real BSEC LP worker, %u telemetry packets, max %u bytes, CRC, wrap, priority, pause, USB veto, stale, checkpoint failure, ADC edge, retry and recovery\n",telemetry,maximum);
    return 0;
}
