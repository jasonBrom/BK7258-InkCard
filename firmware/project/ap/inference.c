/* BSEC classification is a separate instance. For a single sensor, HP-354
 * acquisition, live classification, forced IAQ and four-temperature scans
 * are scheduled exclusively. Neither data nor state crosses those paths. */
#include "inference.h"
#include "storage.h"
#include "hp354.h"
#include "lab_model.h"
#include "bsec_interface.h"
#include "bsec_selectivity.h"
#if __has_include("factory_odor.inc")
#include "factory_odor.inc"
#else
#define INK_FACTORY_ID 0u
#endif
#include <string.h>

#define MS_NS 1000000LL
#define COUNT(x) (sizeof(x)/sizeof((x)[0]))
_Static_assert(BSEC_MAX_PROPERTY_BLOB_SIZE==AI_LIMIT,"Use Sel_IAQ 3.3.0.1");
static _Alignas(8) uint8_t memory[4096],work[BSEC_MAX_WORKBUFFER_SIZE],blob[AI_OFFSET+AI_LIMIT+4];
#if INK_FACTORY_ID
_Static_assert(sizeof ink_factory_model==sizeof blob,"ICM3 length");
#endif
static bsec_bme_settings_t settings;
static hp_run_t sweep;
static uint32_t zero,due;
static bool running;
/* Paired lab mode only. The BME is idle on both sides of this change.
 * Use immutable Bosch 3.2.1 vectors, no user-supplied heater values. */
static void select_heater(bool experiment){
    static const uint16_t temp[2][HP_POINTS]={{320,100,100,100,200,200,200,320,320,320},{210,265,265,320,320,265,210,155,100,155}};
    static const uint16_t wait[2][HP_POINTS]={{5,2,10,30,5,5,5,5,5,5},{24,2,22,2,22,24,24,24,24,24}};
    memcpy(hp_temperature,temp[experiment],sizeof hp_temperature);
    memcpy(hp_multiplier,wait[experiment],sizeof hp_multiplier);
}

bool inference_active(void){return running;}
void inference_stop(inference_t *r,unsigned state)
{
    if(running)hp_sensor_stop();
    if(r->profile501)select_heater(false);
    running=false;
    r->state=(uint8_t)state;
}
static bool fail(inference_t *r,uint8_t state,int error)
{
    r->error=error;
    inference_stop(r,state);
    return false;
}
static bool valid_name(const uint8_t *b)
{
    /* Match the built-in font. Refuse truncated text, controls and hidden tails. */
    unsigned n=0,i=0;
    while(i<AI_NAME && b[i]){
        unsigned x=b[i++];
        if(x<32)return false;
        if(x>126){
            if(x<0xe4 || x>0xe9 || i+1>=AI_NAME || (b[i]&192)!=128 || (b[i+1]&192)!=128)return false;
            x=((x&15)<<12)|((b[i]&63)<<6)|(b[i+1]&63);i+=2;
            if(x<0x4e00 || x>0x9fff)return false;
        }
        if(++n>10)return false;
    }
    if(!n || i==AI_NAME || b[0]==' ' || b[i-1]==' ')return false;
    for(;i<AI_NAME;i++)if(b[i])return false;
    return true;
}
static int decode_model(inference_t *r,unsigned sz)
{
    r->state=AI_FORMAT;
    if((sz!=sizeof blob && sz!=LAB_SIZE) || blob[4]<2 || blob[4]>4)return -1;
    uint32_t crc=badge_crc32(blob,sz-4);
    if(lab_u32(blob+sz-4)!=crc)return -1;
    int len=AI_LIMIT;
    if(sz==LAB_SIZE){
        if(!lab_valid_body(blob))return -1;
        r->local=true;
        len=LAB_SIZE;
    }else if(memcmp(blob,"ICM3",4) || blob[5] || (blob[6]|(blob[7]<<8))!=AI_LIMIT)return -1;
    r->count=blob[4];
    for(unsigned i=0;i<r->count;i++){
        uint8_t *name=blob+8+i*AI_NAME;
        if(!valid_name(name))return -1;
        for(unsigned k=0;k<i;k++)if(!memcmp(r->name[k],name,AI_NAME))return -1;
        memcpy(r->name[i],name,AI_NAME);
    }
    for(unsigned i=8+r->count*AI_NAME;i<AI_OFFSET;i++)if(blob[i])return -1;
    r->id=crc;
    return len;
}
static int load_mounted(inference_t *r,bool has_card)
{
    const char *path="GASMODEL.BIN";
    int sz=has_card?storage_size(path):-1;
    if(has_card && sz==-1){
        path="GASMODEL.OLD";
        sz=storage_size(path);
    }
    if(has_card && sz==-1){
        path="BOSCH.BIN";
        sz=storage_size(path);
    }
    if(sz==-1){
        /* No named odour model on the TF card. Keep the Bosch reference
         * channels explicitly distinct from a trained or safety result. */
        r->reference=true;r->count=2;
        strcpy(r->name[0],"匹配硫类参考特征");strcpy(r->name[1],"未匹配硫类参考特征");
        return sizeof bsec_config_selectivity;
    }
    if(sz<0){r->state=AI_MISSING;return -1;}
    r->state=AI_FORMAT;
    if((unsigned)sz>sizeof blob || sz==0 || (sz==LAB_SIZE && path[0]!='G') ||
       !storage_read(path,blob,(unsigned)sz))return -1;
    return decode_model(r,(unsigned)sz);
}
/* A size probe and the actual bytes must come from the same mount.
 * Retry the entire read at most once. Do not retry a sensor start. */
static int load(inference_t *r,bool has_card)
{
    if(!has_card)return load_mounted(r,false);
    bool failed=false;
    for(unsigned i=1;i<=2;i++){
        *r=(inference_t){.tf_attempts=(uint8_t)i};
        storage_read_begin();
        int n=load_mounted(r,true);
        storage_read_end();
        if(n>0 && !r->reference)return n;
        if(n>0 && !failed)return n;
        failed=true;
    }
    *r=(inference_t){.state=r->state==AI_FORMAT?AI_FORMAT:AI_MISSING,.fallback=3,.tf_attempts=2};
    return -1;
}
static bool control(inference_t *r,uint32_t now)
{
    int64_t ns=((int64_t)(uint32_t)(now-zero)+1)*MS_NS;
    int rc=bsec_sensor_control(memory,ns,&settings);
    if(rc<0)return fail(r,AI_CONFIG,rc);
    if(running && !settings.op_mode)return fail(r,r->complete?AI_NO_RESULT:AI_INCOMPLETE,0);
    /* A model with another profile cannot use this sensor configuration. */
    if(settings.op_mode!=2 || settings.heater_profile_len!=HP_POINTS || !settings.run_gas ||
       settings.temperature_oversampling!=2 || settings.pressure_oversampling!=5 ||
       settings.humidity_oversampling!=1)return fail(r,AI_PROFILE,0);
    for(int i=0;i<HP_POINTS;i++)
        if(settings.heater_temperature_profile[i]!=hp_temperature[i] ||
           settings.heater_duration_profile[i]!=hp_multiplier[i])return fail(r,AI_PROFILE,0);
    int64_t wait=(settings.next_call-ns+MS_NS-1)/MS_NS;
    if(wait<1 || wait>140)return fail(r,AI_PROFILE,0);
    due=now+(uint32_t)wait;
    return true;
}
static bool configure(inference_t *r,int len,uint32_t now)
{
    if(r->local){zero=due=now;return true;}
    if(bsec_get_instance_size()>sizeof memory)return fail(r,AI_CONFIG,-800);
    memset(memory,0,sizeof memory);
    memset(&settings,0,sizeof settings);
    int rc=bsec_init(memory);
    if(!rc)rc=bsec_set_configuration(memory,r->reference?bsec_config_selectivity:blob+AI_OFFSET,(uint32_t)len,work,sizeof work);
    if(rc)return fail(r,AI_CONFIG,rc);
    bsec_sensor_configuration_t req[AI_NAMES]={0},needed[BSEC_MAX_PHYSICAL_SENSOR]={0};
    uint8_t n=COUNT(needed);
    for(unsigned i=0;i<r->count;i++){
        req[i].sensor_id=(uint8_t)(BSEC_OUTPUT_GAS_ESTIMATE_1+i);
        req[i].sample_rate=BSEC_SAMPLE_RATE_SCAN;
    }
    rc=bsec_update_subscription(memory,req,r->count,needed,&n);
    if(rc!=BSEC_OK)return fail(r,AI_CONFIG,rc);
    zero=now;
    if(!control(r,now))return false;
    return true;
}
bool inference_probe(const uint8_t *bytes,unsigned size,uint32_t *id)
{
    if(!bytes || !id || running || (size!=sizeof blob && size!=LAB_SIZE))return false;
    inference_t parsed={0};
    memcpy(blob,bytes,size);
    int len=decode_model(&parsed,size);
    if(len<=0 || !configure(&parsed,len,0))return false;
    *id=parsed.id;return true;
}
static bool begin_model(inference_t *r,uint32_t now,int len)
{
    if(len<=0)return false;
    if(!configure(r,len,now))return false;
    uint32_t sensor=0,session=0;
    if(!hp_sensor_open(&sensor,&session)||!hp_start(&sweep,sensor,sensor,session,0)){
        hp_sensor_stop();return fail(r,AI_SENSOR,0);
    }
    running=true;r->state=AI_ACTIVE;
    return true;
}
bool inference_start(inference_t *r,uint32_t now,bool has_card)
{
    if(running)return false;
    memset(r,0,sizeof *r);
    return begin_model(r,now,load(r,has_card));
}
uint32_t inference_builtin_id(void){return INK_FACTORY_ID;}

/* Only used by the foreground task after an unsuccessful TF transaction.
 * Read the file with the normal file parser, without starting the sensor. */
uint32_t inference_disk_id(void)
{
    inference_t q={0};
    if(running || load(&q,true)<=0 || q.reference)return 0;
    return q.id;
}

bool inference_custom(inference_t *r,uint32_t now,bool has_card,uint32_t prior)
{
    if(!r || running)return false;
    *r=(inference_t){0};
    int n=has_card?load(r,true):-1;
    if(n>0 && !r->reference && (!prior || r->id!=prior)){
        return begin_model(r,now,n);
    }
    if(has_card && n<=0)return false;
#if INK_FACTORY_ID
    unsigned fallback=!has_card?1u:r->reference?2u:4u;
    *r=(inference_t){.embedded=true,.fallback=(uint8_t)fallback,.tf_attempts=r->tf_attempts};
    memcpy(blob,ink_factory_model,sizeof blob);
    n=decode_model(r,sizeof blob);
    if(n!=AI_LIMIT || r->id!=INK_FACTORY_ID || r->count!=2)return fail(r,AI_FORMAT,0);
    return begin_model(r,now,n);
#else
    return fail(r,AI_FORMAT,0);
#endif
}
/* Explicit one-shot retry on the paired USB channel. Never use these bytes
 * from the local menu, as a reference or as an automatic fallback. */
bool inference_trial(inference_t *r,uint32_t now,const uint8_t *data,unsigned size)
{
    if(running)return false;
    *r=(inference_t){.usb_trial=true,.state=AI_FORMAT};
    if(!data || size!=sizeof blob)return false;
    memcpy(blob,data,size);
    return begin_model(r,now,decode_model(r,size));
}
static bool predict(inference_t *r,hp_sample_t p)
{
    if((p.flags&0xa0u)!=0xa0u)return true;
    if(r->votes && !sweep.filled && (p.step!=0 || !hp_adjacent(&sweep,p)))r->votes=0;
    unsigned dropped=sweep.dropped;
    bool complete=hp_accept(&sweep,p);
    r->complete=sweep.accepted;r->rejected=sweep.dropped;
    memcpy(r->reasons,sweep.reasons,sizeof r->reasons);
    if(sweep.dropped!=dropped)r->votes=0;
    if(r->local){
        if(!complete)return true;
        for(int i=0;i<HP_POINTS;i++)r->resistance[i]=sweep.p[i].ohms;
        int k=lab_choose(blob,r->resistance);
        if(k<0)r->votes=0;
        else{
            ++r->usable;
            if(r->votes && r->candidate==(uint8_t)k)++r->votes;
            else{r->candidate=(uint8_t)k;r->votes=1;}
            if(r->votes>=2){
                r->best=(uint8_t)k;inference_stop(r,AI_OK);return false;
            }
        }
        if(sweep.accepted>=5)return fail(r,AI_NO_RESULT,0);
        return true;
    }
    /* Preserve gas-valid endpoint order for the Bosch state machine. A
     * heat-unstable cycle cannot vote, be displayed or become a label. */
    if(!hp_gas_endpoint(p))return true;
    const uint8_t ids[]={BSEC_INPUT_HEATSOURCE,BSEC_INPUT_TEMPERATURE,BSEC_INPUT_HUMIDITY,
        BSEC_INPUT_PRESSURE,BSEC_INPUT_GASRESISTOR,BSEC_INPUT_PROFILE_PART};
    const float values[]={0.0f,p.temp*.01f,p.rh*.01f,(float)p.pa,(float)p.ohms,(float)p.step};
    bsec_input_t in[COUNT(ids)]={0};
    bsec_output_t out[BSEC_NUMBER_OUTPUTS]={0};
    uint8_t used=0,count=COUNT(out);
    for(unsigned i=0;i<COUNT(ids);i++){
        if((settings.process_data & (1u<<(ids[i]-1)))==0)continue;
        in[used].sensor_id=ids[i];in[used].signal=values[i];
        in[used++].time_stamp=((int64_t)(uint32_t)(p.ms-zero)+1)*MS_NS;
    }
    if(!used)return fail(r,AI_CONFIG,-802);
    int rc=bsec_do_steps(memory,in,used,out,&count);
    if(rc<0)return fail(r,AI_CONFIG,rc);
    if(!complete)return true;
    const bool extended=odor_session(r->id,r->reference,r->local);
    uint32_t current[HP_POINTS];
    for(int i=0;i<HP_POINTS;i++)current[i]=sweep.p[i].ohms;
    r->gate=extended?(uint8_t)odor_gate(sweep.cycle,r->complete,p.ms-zero,r->votes!=0,r->resistance,current):0;
    memcpy(r->resistance,current,sizeof current);
    if(r->gate)r->votes=0;
    memset(r->score,0,sizeof r->score);
    unsigned mask=0,sum=0,best=0;
    for(unsigned i=0;i<count;i++){
        unsigned k=(unsigned)out[i].sensor_id-BSEC_OUTPUT_GAS_ESTIMATE_1;
        float v=out[i].signal;
        if(k>=r->count || out[i].accuracy!=3 || !(v>=0.0f && v<=1.0f) || (mask&(1u<<k)))continue;
        mask|=1u<<k;
        r->score[k]=(uint16_t)(v*1000.0f+.5f);
        sum+=r->score[k];
        if(r->score[k]>r->score[best])best=k;
    }
    /* Reject ties, missing channels, low-accuracy frames and isolated
     * predictions. Scores are BSEC model outputs, not field accuracy. */
    if(r->gate!=1 && rc==BSEC_OK && mask==(1u<<r->count)-1 && sum>=995 && sum<=1005 && r->score[best]>=750){
        ++r->usable;
        if(r->votes && r->candidate==best)++r->votes;
        else {r->candidate=(uint8_t)best;r->votes=1;}
        if(r->votes>=2){
            r->best=(uint8_t)best;
            inference_stop(r,AI_OK);
            return false;
        }
    }else r->votes=0;
    if(!extended && sweep.accepted>=5)return fail(r,AI_NO_RESULT,rc);
    return true;
}
/* Continuous HP-354 sampling for a paired computer. Take no data from the
 * IAQ feed and do not evaluate or learn class names during collection. */
bool inference_collect(inference_t *r,uint32_t ms)
{
    if(running || !r)return false;
    uint8_t goal=r->capture_goal,tag=r->capture_tag;
    bool other=r->profile501;
    *r=(inference_t){.capture_goal=goal,.capture_tag=tag,.profile501=other,
        .offline=r->offline,.batch_no=r->batch_no,.batch_total=r->batch_total};
    if(other && (!goal || (goal>AI_CAPTURE_MAX && !(r->offline && goal==AI_HALF_HOUR)) || tag>3))return fail(r,AI_CONFIG,-805);
    if(!goal || (goal>AI_CAPTURE_MAX && !capture_limit(goal)) || (goal==AI_SHORT_CHECK && tag) || tag>3)return fail(r,AI_CONFIG,-803);
    uint32_t sensor=0,session=0;
    select_heater(other);
    if(!hp_sensor_open(&sensor,&session) || !hp_start(&sweep,1,1,session,tag)){
        hp_sensor_stop();return fail(r,AI_SENSOR,-804);
    }
    zero=due=ms;running=true;r->state=AI_ACTIVE;
    return true;
}
const hp_wire_t *inference_record(void){return &sweep.feed;}
static unsigned collect_step(inference_t *r,uint32_t ms)
{
    /* No indefinite heater run, even with a host that keeps polling. */
    uint32_t limit=capture_limit(r->capture_goal);
    r->capture_ms=ms-zero;
    if(limit && r->capture_ms>=limit){
        inference_stop(r,r->complete?AI_CAPTURED:AI_INCOMPLETE);return 0;
    }
    if(r->capture_ms>=30000u+(r->profile501?53760u:21560u)*r->capture_goal){
        inference_stop(r,AI_INCOMPLETE);return 0;
    }
    if(!badge_due(ms,due))return due-ms;
    hp_sample_t p[3];
    int n=hp_sensor_read(p);
    if(n<0 || n>3){fail(r,AI_SENSOR,n);return 0;}
    for(int i=0;i<n;i++){
        bool ok=hp_accept(&sweep,p[i]);
        r->complete=sweep.accepted;r->rejected=sweep.dropped;
        memcpy(r->reasons,sweep.reasons,sizeof r->reasons);
        if(!ok)continue;
        for(int j=0;j<HP_POINTS;j++)r->resistance[j]=sweep.p[j].ohms;
        if(limit && r->complete>=AI_HALF_HOUR){inference_stop(r,AI_INCOMPLETE);return 0;}
        if(r->complete==r->capture_goal){
            inference_stop(r,AI_CAPTURED);return 0;
        }
    }
    due=ms+35u;
    return 35u;
}
unsigned inference_step(inference_t *r,uint32_t ms)
{
    if(!running)return 0;
    if(r->capture_goal)return collect_step(r,ms);
    if((uint32_t)(ms-zero)>(odor_session(r->id,r->reference,r->local)?ODOR_SESSION_MS:90000u)){fail(r,r->complete?AI_NO_RESULT:AI_INCOMPLETE,0);return 0;}
    if(!badge_due(ms,due))return due-ms;
    if(r->local)due=ms+35u;
    else if(!control(r,ms))return 0;
    if(r->local || settings.trigger_measurement){
        hp_sample_t p[3];
        int count=hp_sensor_read(p);
        if(count<0 || count>3){fail(r,AI_SENSOR,count);return 0;}
        for(int i=0;i<count;i++)if(!predict(r,p[i]))return 0;
    }
    return due-ms;
}
