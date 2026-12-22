#include "air_usb.h"
#include "monitor.h"
#include <os/os.h>
#include <string.h>

enum { CAP_KEEP=3, CAP_LEASE_MS=18000, CAP_LINGER_MS=60000 };
static bool allowed, requested, demo_request, demo_used;
static aux_result_t aux_result;
static bool aux_busy(void)
{
    return aux_result.state==AUX_QUEUED || aux_result.state==AUX_RUNNING;
}
bool air_usb_aux_begin(bool idle)
{
    uint32_t f=rtos_enter_critical();
    bool run=false;
    if(aux_result.state==AUX_QUEUED){
        run=idle && !requested && !demo_request;
        aux_result.state=run?AUX_RUNNING:AUX_CANCEL;
        if(run)allowed=false;
    }
    rtos_exit_critical(f);
    return run;
}
void air_usb_aux_finish(const aux_result_t *out)
{
    uint32_t f=rtos_enter_critical();
    if(aux_result.state==AUX_RUNNING && out &&
       (out->state==AUX_DONE || out->state==AUX_CANCEL))aux_result=*out;
    rtos_exit_critical(f);
}
/* The paired local transport can request a single bounded demonstration
 * per boot. No user-provided bitmaps, timing, registers or voltage input. */
bool air_usb_demo(bool idle)
{
    uint32_t f=rtos_enter_critical();
    bool run=demo_request && idle && !requested;
    demo_request=false;
    if(run){allowed=false;demo_used=true;}
    rtos_exit_critical(f);
    return run;
}
static inference_t last;
static uint32_t ticket;
typedef struct {
    uint32_t nonce;
    uint8_t goal, tag;
    bool profile501,lan;
    timed_meta_t meta;
} batch_t;
typedef struct {
    uint32_t crc;
    uint16_t cycle;
    uint8_t rows[HP_POINTS][HP_BLOCK];
} rowset_t;
static batch_t pending, batch;
static timed_result_t stored;
void air_usb_metadata(timed_meta_t *meta){ *meta=batch.meta; } /* app task only */
void air_usb_stored(const timed_result_t *v){
    uint32_t f=rtos_enter_critical();
    stored=*v;
    rtos_exit_critical(f);
}
static bool timed_start(batch_t *b,const uint8_t *d){
    if(!capture_limit(b->goal) || memcmp(d+8,"T01",3))return false;
    timed_meta_t *m=&b->meta;
    m->nonce=b->nonce;m->role=d[11];
    m->raw_version=d[168]==13?13:12; /* Legacy Studio T01 pins 3.0.12 for byte-identical archives. */
    memcpy(&m->board,d+12,4);memcpy(&m->sensor,d+16,4);
    if(!m->board || !m->sensor || m->sensor>0x7fffffffu || m->role>3 ||
       ((m->role==1 || m->role==2)!=(b->tag!=0)) ||
       (b->goal==AI_SHORT_CHECK && m->role!=0))return false;
    static const char mask[]="dddd-dd-ddTdd:dd:dd.dddZ";
    for(unsigned i=0;i<24;i++){
        char c=d[20+i];
        if(mask[i]=='d'?(c<'0'||c>'9'):c!=mask[i])return false;
        m->iso[i]=c;
    }
    for(unsigned i=0;i<4;i++){
        const uint8_t *s=d+44+31*i;
        if(!s[0] || s[30])return false;
        for(unsigned j=0;j<30 && s[j];j++){
            if(s[j]<32 || s[j]==127)return false;
            m->names[i][j]=(char)s[j];
        }
    }
    return true;
}
static rowset_t history[CAP_KEEP];
static uint16_t produced;
static uint32_t heard;
static bool stopped;

static void put_u32(uint8_t *dest,uint32_t x){memcpy(dest,&x,4);}
static void put_u16(uint8_t *dest,uint16_t x){memcpy(dest,&x,2);}
static uint32_t get_u32(const uint8_t *src){uint32_t x;memcpy(&x,src,4);return x;}
_Static_assert(HP_POINTS*HP_BLOCK==200,"Update the two 100-byte downloads");

#include "ink_update.h"
#include "model_usb.inc"

/* The input loop has the last word if a key, cable or page changes. */
bool air_usb_poll(bool idle,const inference_t *hp)
{
    uint32_t now=rtos_get_time();
    uint32_t f=rtos_enter_critical();
    bool run=requested && idle;
    requested=false;
    allowed=idle && !run && !aux_busy() && !put_active();
    if(hp){
        bool new_result=last.state!=AI_OK;
        last=*hp;
        if(new_result && hp->state==AI_OK && !hp->reference && !hp->usb_trial && !hp->embedded && !hp->capture_goal && put.present && hp->count>=2){
            put.model_id=hp->id;put.kind=hp->local?2u:1u;put.channels=hp->count;
        }
    }
    if(run){
        ticket++;
        batch=pending;
        stored=(timed_result_t){0};
        produced=0;heard=now;stopped=false;
        last=(inference_t){.state=AI_WAIT,.capture_goal=batch.goal,.capture_tag=batch.tag};
    }
    rtos_exit_critical(f);
    return run;
}
void air_usb_setup(inference_t *request)
{
    uint32_t f=rtos_enter_critical();
    /* Explicit paired scan selects the user's TF model. Physical menu
     * reference scans still bypass installed models. */
    request->reference=false;
    request->usb_trial=!batch.goal && batch.nonce!=0;
    request->capture_goal=batch.goal;
    request->capture_tag=batch.tag;
    request->profile501=batch.profile501;
    rtos_exit_critical(f);
}
bool air_usb_lease(void)
{
    uint32_t now=rtos_get_time();
    uint32_t f=rtos_enter_critical();
    if((int32_t)(now-heard)>=CAP_LEASE_MS)stopped=true;
    bool ok=batch.goal && !stopped;
    rtos_exit_critical(f);
    return ok;
}
void air_usb_record(const inference_t *hp,const hp_wire_t *wire)
{
    if(!hp || !wire || !hp->capture_goal || !hp->complete || !wire->completed)return;
    uint32_t f=rtos_enter_critical();
    if(hp->capture_goal==batch.goal && hp->capture_tag==batch.tag &&
       hp->complete==produced+1 && hp->complete<=batch.goal){
        rowset_t *r=&history[produced%CAP_KEEP];
        r->cycle=wire->completed;r->crc=wire->crc;
        memcpy(r->rows,wire->rows,sizeof r->rows);
        ++produced;
        last=*hp;
    }
    rtos_exit_critical(f);
}

/* Operation 3 reads an accepted cycle in two parts, also renewing the host
 * lease. Order zero polls progress only. Both parts carry the original CRC,
 * cycle number and ticket. Never export hardware identifiers or model data. */
static void fetch(uint8_t data[192],uint8_t op,bool lan)
{
    uint8_t part=data[2],order=data[3];
    uint32_t id=get_u32(data+4);
    memset(data,0,192);
    data[0]='A';data[2]=3;data[3]=part;
    uint32_t now=rtos_get_time();
    uint32_t f=rtos_enter_critical();
    int32_t age=(int32_t)(now-heard);
    if(lan!=batch.lan || !id || id!=batch.nonce || !batch.goal || age>=CAP_LINGER_MS)data[1]=3;
    else if(part>1 || order>batch.goal)data[1]=2;
    else{
        if(op==4 || age>=CAP_LEASE_MS)stopped=true;
        if(!stopped)heard=now;
        put_u32(data+4,id);put_u32(data+8,ticket);
        data[12]=last.capture_goal?last.state:AI_CANCEL;
        data[13]=batch.goal;data[14]=batch.tag;
        if(batch.profile501)memcpy(data+168,"EXP501v1",8);
        put_u16(data+16,produced);put_u16(data+18,last.rejected);
        _Static_assert(HP_REASONS==5,"Q1 layout");
        unsigned sum=0;
        for(unsigned i=0;i<HP_REASONS;i++)sum+=last.reasons[i];
        if(sum==last.rejected){
            data[128]='Q';data[129]='1';
            for(unsigned i=0;i<HP_REASONS;i++)put_u16(data+130+2*i,last.reasons[i]);
        }
        if(capture_limit(batch.goal)){
            data[140]='T';data[141]='1';data[142]=stored.status;data[143]=batch.meta.role;
            put_u32(data+144,last.capture_ms);put_u32(data+148,stored.raw_crc);
            put_u32(data+152,stored.label_crc);put_u32(data+156,stored.raw_size);
            put_u32(data+160,stored.label_size);
        }
        if(order && order<=produced && op==3){
            if(produced-order>=CAP_KEEP)data[1]=4;
            else{
                const rowset_t *v=&history[(order-1)%CAP_KEEP];
                data[15]=order;
                put_u16(data+20,v->cycle);put_u32(data+24,v->crc);
                memcpy(data+28,(const uint8_t *)v->rows+100u*part,100);
            }
        }
    }
    rtos_exit_critical(f);
}

static void air_reply(uint8_t data[192],bool ready,bool lan)
{
    uint8_t op=data[1];
    if(op>=8 && op<=14){model_command(data,ready);return;}
    if(op==3 || op==4){fetch(data,op,lan);return;}
    if(op==6 || op==7){
        static const char trigger[]="AUX-ONCE-300";
        bool consent=!memcmp(data+2,trigger,sizeof trigger);
        memset(data,0,192);data[0]='A';data[2]=op;
        uint32_t f=rtos_enter_critical();
        if(op==6){
            if(!consent)data[1]=2;
            else if(!ready || !allowed || requested || demo_request || aux_result.state!=AUX_IDLE)data[1]=1;
            else aux_result.state=AUX_QUEUED;
        }
        _Static_assert(sizeof(aux_result)==68,"Fixed check response size");
        memcpy(data+4,&aux_result,sizeof aux_result);
        rtos_exit_critical(f);
        return;
    }
    if(op==5){
        bool consent=!memcmp(data+2,"TRAIL-ONE-SHOT",14);
        memset(data,0,192);data[0]='A';data[2]=5;
        uint32_t key=rtos_enter_critical();
        if(!consent)data[1]=2;
        else if(!ready || !allowed || requested || demo_request || demo_used || aux_busy())data[1]=1;
        else demo_request=true;
        rtos_exit_critical(key);
        return;
    }
    batch_t next=op==2?(batch_t){.lan=lan,.goal=data[2],.tag=data[3],.nonce=get_u32(data+4)}:(batch_t){0};
    bool timed=op==2 && timed_start(&next,data);
    /* Legacy USB retains its 10-cycle contract. LAN is bounded and can capture unlabelled runs. */
    if(op==2 && !memcmp(data+8,"EXP501v1",8)){
        next.profile501=true;
        if(!lan && (next.goal!=10 || !next.tag)) next.goal=0;
    }
    env_report_t e={0};
    bool fresh=monitor_get(&e);
    memset(data,0,192);
    data[0]='A';data[2]=2;
    uint32_t f=rtos_enter_critical();
    bool can=ready && allowed && !requested && !demo_request && !aux_busy();
    if(op>2 || (op==2 && (!next.goal || (next.goal>AI_CAPTURE_MAX && !timed) || next.tag>3 || !next.nonce)))data[1]=2;
    else if(op==1 || op==2){
        if(can){requested=true;pending=next;}
        else data[1]=1;
    }
    data[3]=can;
    inference_t hp=last;
    uint32_t id=ticket;
    rtos_exit_critical(f);
    const int32_t v[]={
        (int32_t)id, fresh, (int32_t)e.serial,(int32_t)e.published,e.env.valid && e.climate==CLIMATE_OK,e.env.temp_centi,
        (int32_t)e.env.rh_centi,(int32_t)e.env.pressure_pa,(int32_t)e.env.gas_ohm,
        iaq_ready(&e.q)?(int)e.q.iaq10:-1,e.q.accuracy,tvoc_ready(&e.q)?(int)e.q.tvoc_ppb:-1,
        e.q.tvoc_accuracy,e.q.stabilized,e.q.run_in,e.q.restored,e.odor.state,e.odor.delta,
        e.odor.limit,(int32_t)e.odor.events,hp.state,hp.complete,hp.rejected,hp.usable,hp.reference,
        hp.state==AI_OK?hp.best:-1,hp.error,hp.votes
    };
    _Static_assert(4+sizeof v+sizeof hp.resistance+AI_NAME<=188,"Air status too large");
    memcpy(data+4,v,sizeof v);
    memcpy(data+4+sizeof v,hp.resistance,sizeof hp.resistance);
    if(hp.state==AI_OK && hp.best<hp.count && hp.best<AI_NAMES)
        memcpy(data+4+sizeof v+sizeof hp.resistance,hp.name[hp.best],AI_NAME);
    data[188]=AI_CAPTURE_MAX;data[191]=30;
    data[189]=hp.capture_goal;data[190]=hp.capture_tag;
}

void air_usb_reply(uint8_t d[192],bool ready){air_reply(d,ready,false);}

/* Paired LAN can only sample while on the air home page and USB powered.
 * No installs, model/name reads, timed TF commands, aux, demos or arbitrary waveforms. */
void air_lab_reply(uint8_t d[192],bool ready)
{
    uint8_t op=d[1];
    bool supported=(op==0 || op==2 || op==3 || op==4);
    if(!supported || memcmp(d+176,"LAB1",4) ||
       (op==2 && (!d[2] || d[2]>AI_CAPTURE_MAX || d[3]>3 ||
        !get_u32(d+4) || (memcmp(d+8,"STD354v1",8) && memcmp(d+8,"EXP501v1",8))))){
        memset(d,0,192);d[1]=2;
    }else{
        air_reply(d,ready,true);
        if(op==0 || op==2)memset(d+84,0,104);
    }
    d[0]='L';memcpy(d+176,"LAB1",4);d[180]=3;d[181]=0;d[182]=17;
}
