#include "monitor.h"
#include "bk_ef.h"
#include <os/os.h>
#include <assert.h>
#include <stdio.h>

static air_trim_blob_t records[2];
static unsigned writes;
static bool enabled=true,suspended,locked,broken;
static env_report_t latest;
static beken_mutex_t guard;
static uint32_t chip=333;
uint32_t sensors_identity(void){return chip;}
static unsigned slot(const char *key){
    assert(!strcmp(key,"ink.trim0")||!strcmp(key,"ink.trim1"));
    return key[8]-'0';
}
int bk_get_env_enhance(const char *key,void *v,int n)
{
    assert(n==(int)sizeof(air_trim_blob_t));
    memcpy(v,&records[slot(key)],n);return n;
}
int bk_set_env_enhance(const char*key,const void*v,int n)
{
    unsigned i=slot(key);assert(locked && n==(int)sizeof(air_trim_blob_t));
    memcpy(&records[i],v,n);++writes;
    if(broken)records[i].values.value[1]^=1;
    return EF_NO_ERR;
}
int rtos_lock_mutex(beken_mutex_t *p){assert(p==&guard&&!locked);locked=true;return 0;}
int rtos_unlock_mutex(beken_mutex_t *p){assert(p==&guard&&locked);locked=false;return 0;}
#include "trim_store.inc"
int main(void)
{
    for(unsigned unstable=0;unstable<2;unstable++){
        climate_t tmp={.startup=true};
        for(unsigned n=0;n<22;n++){
            int16_t v=(int16_t)(2000+(unstable && (n&1)?32:0));
            reading_t in={true,GAS_VALID,v,6400,101025,56150};
            air_result_t gas={.temp_ok=true,.hum_ok=true,.temp_centi=v,.hum_centi=6400};
            int result=climate_observe(&tmp,&in,&gas,UINT32_MAX-4000u+3000u*n,false);
            assert(result==(n<(unstable?18u:8u)?CLIMATE_WAIT:CLIMATE_OK));
        }
    }
    puts("PASS boot T/RH warmup, three stable pairs, 24..54 second ceiling and rollover");
    trim_load();
    air_trim_t draft;
    assert(monitor_trims(&draft)&&!draft.value[0] && draft.air_only==1 && writes==0);
    records[1]=(air_trim_blob_t){.magic=INK_TRIM_LEGACY,.sensor=chip,.revision=9,
        .values={{-115,-90,35,-124},0}};
    records[1].crc=badge_crc32(&records[1],offsetof(air_trim_blob_t,crc));
    trim_load();assert(monitor_trims(&draft)&&draft.air_only==1 && trim_active==1 && writes==0);
    assert(!memcmp(draft.value,records[1].values.value,sizeof draft.value));
    assert(!records[1].values.air_only && monitor_save_trims(&draft) && !writes);
    records[1].crc^=1;trim_load();
    assert(trim_active==-1 && monitor_trims(&draft)&&draft.air_only==1 && !draft.value[0]);
    memset(records,0,sizeof records);
    puts("PASS continuous LP by default, TRM1 imports all four offsets, no writes, bad slot stays manual");
    draft.air_only=2;assert(!monitor_save_trims(&draft) && writes==0);
    draft.air_only=1;
    draft.value[0]=-150;draft.value[1]=-30;draft.value[2]=-110;draft.value[3]=143;
    assert(monitor_save_trims(&draft)&&writes==1&&trim_active==0);
    assert(monitor_save_trims(&draft)&&writes==1);
    draft.value[2]=70;
    broken=true;
    assert(!monitor_save_trims(&draft)&&writes==2&&climate.trim.value[2]==-110);
    trim_load();assert(trim_active==0&&climate.trim.value[2]==-110);
    suspended=true;assert(!monitor_save_trims(&draft));
    broken=suspended=false;assert(monitor_save_trims(&draft)&&writes==3);
    trim_load();assert(trim_active==1&&climate.trim.value[2]==70);
    draft.value[1]=1001;assert(!monitor_save_trims(&draft)&&writes==3);
    uint32_t t=UINT32_MAX-1000;
    assert(climate_heat(&climate,true,t)==150);
    assert(climate_heat(&climate,false,t)==150&&climate.ramping);
    assert(climate_heat(&climate,false,t+60000u)==90);
    assert(climate_heat(&climate,true,t+60000u)==90);
    assert(climate_heat(&climate,true,t+180000u)==150&&!climate.ramping);
    chip=88;trim_load();assert(trim_active==-1&&climate.trim.value[0]==0);
    chip=333;trim_load();assert(trim_active==1);
    /* Recorded warm restart and an intermittent inconsistent reading. */
    air_result_t q={.temp_centi=2152,.hum_centi=9302,.temp_ok=true,.hum_ok=true};
    reading_t raw={true,GAS_VALID,2152,6332,101653,87491},v=raw;
    assert(climate_feed(&climate,&v,&q,t)==CLIMATE_WAIT);
    q.temp_centi=2141;q.hum_centi=6382;
    v=raw;assert(climate_feed(&climate,&v,&q,t+3000)==CLIMATE_OK);
    assert(v.rh_centi==6452&&v.temp_centi==2141&&v.pressure_pa==101796);
    q.hum_centi=9001;v=raw;assert(climate_feed(&climate,&v,&q,t+6000)==CLIMATE_HELD&&v.rh_centi==6452);
    v=raw;assert(climate_feed(&climate,&v,&q,t+13000)==CLIMATE_WAIT);
    q.hum_centi=6382;
    for(int i=0;i<8;i++){
        v=raw;if(i==3||i>=6){v.temp_centi+=100;q.temp_centi=2241;}else q.temp_centi=2141;
        assert(climate_feed(&climate,&v,&q,t+16000+i*3000u)==CLIMATE_OK);
        assert(v.temp_centi==(i==7?2241:2141));
    }
    assert(climate.trim.air_only);
    latest.serial=991;climate.count=9;
    draft=climate.trim;draft.air_only=0;
    assert(monitor_save_trims(&draft) && latest.serial==991 && climate.count==9);
    trim_load();assert(!climate.trim.air_only && climate.trim.value[2]==70);
    assert(records[trim_active].magic==INK_TRIM_MAGIC);
    puts("PASS explicitly saved TRM2 opt-in survives reboot");
    for(int k=0;k<9;k++){
        climate_t c={.temp=2020,.rh=6490,.last=t,.count=21,.ramping=k==4,.switched=k==7,.last_pa=k==8?101100:101210};
        uint32_t when=t+(k==3?220000u:112000u);
        v=(reading_t){true,GAS_VALID,2038,6380,101210,68110};
        q.temp_centi=k==1?2130:k==6?2000:2038;
        q.hum_centi=k==2?6190:6380;
        v.rh_centi=q.hum_centi;v.temp_centi=q.temp_centi;
        int st=climate_observe(&c,&v,&q,when,k!=5);
        if(!k){
            assert(st==CLIMATE_HELD && v.temp_centi==2020 && v.rh_centi==6490);
            assert(!c.count && c.last==t && v.pressure_pa==101210);
            v=(reading_t){true,GAS_VALID,2038,6380,101210,68110};
            q.temp_centi=2027;q.hum_centi=6430;
            assert(climate_observe(&c,&v,&q,when+3000u,false)==CLIMATE_OK);
            assert(v.temp_centi==2021 && v.rh_centi==6482 && c.tail);
        }else assert(st==CLIMATE_OK && v.temp_centi==q.temp_centi);
    }
    /* Only a prompt two-channel reversal may start settling. Disable
     * it on an unrelated change, even if no trim was configured. */
    uint32_t a=UINT32_MAX-2600u;
    for(unsigned j=0;j<10;j++){
        climate_t c={.temp=2000,.rh=6500,.last=a-110000u,.count=20,.last_pa=101025};
        v=(reading_t){true,GAS_VALID,2018,6380,101025,56150};
        q.temp_centi=2018;q.hum_centi=6380;
        assert(climate_observe(&c,&v,&q,a,true)==CLIMATE_HELD && c.check_tail);
        uint32_t next=a+(j==0?6010u:3000u);
        q.temp_centi=j==1?2016:2006;q.hum_centi=j==2?6386:6430;
        v=(reading_t){true,GAS_VALID,2006,6430,101025,56150};
        if(j==3)climate_heat(&c,true,next),climate_heat(&c,false,next);
        if(j==4)v.pressure_pa+=60;
        assert(climate_observe(&c,&v,&q,next,false)==CLIMATE_OK);
        if(j<5){assert(!c.tail && !c.check_tail && v.temp_centi==q.temp_centi && v.rh_centi==q.hum_centi);continue;}
        assert(c.tail && !c.check_tail && v.temp_centi==2001 && v.rh_centi==6491);
        for(unsigned i=2;i<=12;i++){
            uint32_t at=a+i*3000u;
            int dt=i>=4?(j==6?100:j==7?-100:0):0;
            int dh=i>=4?(j==8?500:j==9?-500:0):0;
            q.temp_centi=2006+dt;q.hum_centi=6430+dh;
            v=(reading_t){true,GAS_VALID,q.temp_centi,q.hum_centi,101025,56150};
            assert(climate_observe(&c,&v,&q,at,false)==CLIMATE_OK);
            assert(c.tail==(i<(j==5?9u:4u)));
            if(i>=5){
                if(dt)assert(v.temp_centi==q.temp_centi);
                if(dh)assert(v.rh_centi==q.hum_centi);
            }
        }
    }
    for(int shift=-500;shift<=500;shift++){
        int x=climate_blend(3500,3500+shift,80);
        assert(abs(x-3500-shift)<=80 && abs(x-3500)<=abs(shift));
        int y=climate_blend(-1000,-1000+shift,10);
        assert(abs(y+1000-shift)<=10 && abs(y+1000)<=abs(shift));
    }
    puts("PASS bounded 27 s dual-signal settling, idle power change, pressure jump, 2nd sample response to real steps, rollover");
    puts("PASS climate single-point recovery, power and step bypass, persistent air-only option");
    chip=0;trim_load();assert(!monitor_trims(&draft));
    puts("PASS climate restart gate, outlier/step, old/expired, USB ramps, per-sensor CRC slots, readback failure and write budget");
}
