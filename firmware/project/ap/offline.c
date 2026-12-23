/* The lab channel cannot select a file name, arbitrary heater waveform or
 * firmware operation. A submission is bounded, keyed by a nonzero job ID,
 * and written into a new directory. Existing captures are never replaced. */
#include "offline.h"
#include "board_io.h"
#include "badge_core.h"
#include "terminal.h"
#include "ff.h"
#include <os/os.h>
#include <stdio.h>
#include <string.h>

enum { BAD_INPUT=1, BUSY=2, NO_CARD=3, LOW=4, IO_FAIL=5, INVALID=6,
       STOPPED=7, SENSOR_FAIL=8, DELAY=9, LOST=10, EXISTS=11, ABORTED=12 };
enum { J_LINE=81, J_BYTES=10*J_LINE, J_MAX=200 };
typedef struct {
    uint32_t id,start;
    uint8_t hp,goal,repeat,tag;
} plan_t;
typedef struct {
    plan_t p;
    uint16_t total,discarded,mv;
    uint8_t state,segment,count,reason,ready,usb,card;
} status_t;
typedef struct {
    uint32_t id;
    uint8_t segment,order,part;
} read_req_t;
static status_t shared;
static bool cancelled,can_read;
static struct {
    unsigned state,err;
    read_req_t q;
    uint8_t body[108];
} mail;
static struct {
    status_t s;
    uint32_t epoch,since;
    unsigned last_drop;
    bool created,broken;
} owner;
static FATFS fs;
static FIL file;
static uint8_t line[J_BYTES+1],verify[J_BYTES+1];
static uint16_t get16(const void *p){uint16_t n;memcpy(&n,p,2);return n;}
static uint32_t get32(const void *p){uint32_t n;memcpy(&n,p,4);return n;}
static void set16(void *p,unsigned n){uint16_t v=n;memcpy(p,&v,2);}
static void set32(void *p,uint32_t n){memcpy(p,&n,4);}
static bool active(unsigned state){return state>=JOB_QUEUED && state<=JOB_REST;}
static unsigned segments(plan_t p){return p.repeat*(p.hp==3?2u:1u);}
static bool is501(plan_t p,unsigned seg){return p.hp==2 || (p.hp==3 && !(seg&1u));}
static bool valid_plan(plan_t p){
    return p.id && p.id<=0x0fffffffu && p.start && p.tag<=2 &&
        p.hp>=1 && p.hp<=3 && p.repeat && p.repeat<=48 &&
        ((p.goal && p.goal<=AI_CAPTURE_MAX) || p.goal==AI_HALF_HOUR);
}
bool job_busy(void){
    uint32_t f=rtos_enter_critical();bool b=active(shared.state);
    rtos_exit_critical(f);return b;
}
void job_cancel(void){
    uint32_t f=rtos_enter_critical();if(active(shared.state))cancelled=true;rtos_exit_critical(f);
}
bool job_cancelled(void){
    uint32_t f=rtos_enter_critical();bool b=cancelled;rtos_exit_critical(f);return b;
}
static void publish(void){
    uint32_t f=rtos_enter_critical();
    shared=owner.s;shared.ready=0;can_read=false;
    rtos_exit_critical(f);
}
static void base_path(char *buf,unsigned n,uint32_t id){
    snprintf(buf,n,"1:/J%07lX",(unsigned long)id);
}
static void path(char *buf,unsigned n,uint32_t id,unsigned seg){
    snprintf(buf,n,"1:/J%07lX/B%03u.CSV",(unsigned long)id,seg);
}
static bool same_card(uint32_t epoch){return card_present() && card_change_count()==epoch;}
static bool mount_job(uint32_t epoch){
    if(!same_card(epoch) || !card_start())return false;
    if(f_mount(&fs,"1:",1)==FR_OK && same_card(epoch))return true;
    f_mount(NULL,"1:",0);card_stop();return false;
}
static bool unmount_job(bool ok,uint32_t epoch){
    FRESULT r=f_mount(NULL,"1:",0);
    card_stop();return ok && r==FR_OK && same_card(epoch);
}
/* Only a verified tail is appended. Any torn tail stays on the original
 * medium for recovery. Never repair, truncate or overwrite existing files. */
static bool append_checked(const char *name,const uint8_t *data,unsigned n,unsigned offset){
    if(n>J_BYTES || !same_card(owner.epoch))return false;
    if(f_open(&file,name,FA_WRITE|(offset?0:FA_CREATE_NEW))!=FR_OK)return false;
    UINT got=0;
    bool ok=f_size(&file)==offset && (!offset || f_lseek(&file,offset)==FR_OK) &&
        same_card(owner.epoch) && f_write(&file,data,n,&got)==FR_OK && got==n &&
        f_sync(&file)==FR_OK;
    if(f_close(&file)!=FR_OK || !ok || !same_card(owner.epoch) || !card_sync())return false;
    if(f_open(&file,name,FA_READ)!=FR_OK)return false;
    ok=f_size(&file)==offset+n && (!offset || f_lseek(&file,offset)==FR_OK) &&
        f_read(&file,verify,n,&got)==FR_OK && got==n && !memcmp(data,verify,n);
    return f_close(&file)==FR_OK && ok && same_card(owner.epoch);
}
static unsigned create_plan(void){
    if(!mount_job(owner.epoch))return NO_CARD;
    plan_t p=owner.s.p;char name[36];base_path(name,sizeof name,p.id);
    FRESULT r=f_mkdir(name);
    if(r!=FR_OK){unmount_job(false,owner.epoch);return r==FR_EXIST?EXISTS:IO_FAIL;}
    snprintf(name,sizeof name,"1:/J%07lX/PLAN.BIN",(unsigned long)p.id);
    uint8_t data[20]={0};memcpy(data,"J017",4);
    set32(data+4,p.id);set32(data+8,p.start);
    data[12]=p.hp;data[13]=p.goal;data[14]=p.repeat;data[15]=p.tag;
    set32(data+16,badge_crc32(data,16));
    bool ok=append_checked(name,data,sizeof data,0);
    snprintf(name,sizeof name,"1:/J%07lX/TASK.TXT",(unsigned long)p.id);
    int n=snprintf((char*)line,sizeof line,"InkCard 4.0.13\r\njob=J%07lX\r\nutc=%lu\r\nprofile=%s\r\ntarget=%u%s\r\nrepeat=%u\r\ntag=%u\r\n",
        (unsigned long)p.id,(unsigned long)p.start,p.hp==1?"HP-354":p.hp==2?"HP-501":"HP-354,HP-501",
        p.goal==AI_HALF_HOUR?30u:p.goal,p.goal==AI_HALF_HOUR?" min":" cycles",p.repeat,p.tag);
    ok=ok && n>0 && n<J_BYTES && append_checked(name,line,(unsigned)n,0);
    return unmount_job(ok,owner.epoch)?0:IO_FAIL;
}
static bool seal_job(void){
    if(!mount_job(owner.epoch))return false;
    char name[36];status_t *s=&owner.s;
    snprintf(name,sizeof name,"1:/J%07lX/END.TXT",(unsigned long)s->p.id);
    int n=snprintf((char*)line,sizeof line,"state=%u\r\nreason=%u\r\nsegment=%u\r\nverified=%u\r\nrejected=%u\r\nelapsed_ms=%lu\r\n",
        s->state,s->reason,s->segment,s->total,s->discarded,(unsigned long)(rtos_get_time()-owner.since));
    return unmount_job(n>0 && n<J_BYTES && append_checked(name,line,(unsigned)n,0),owner.epoch);
}
/* 13 standard decimal integer columns; widths allow constant-time seek.
 * All 10 rows retain the original per-cycle sensor CRC32. */
static bool encode(const hp_wire_t *w){
    status_t *s=&owner.s;
    if(!w || !w->completed || badge_crc32(w->rows,200)!=w->crc)return false;
    for(unsigned i=0;i<10;i++){
        const uint8_t *b=w->rows[i];
        if(get16(b)!=w->completed || b[17]!=i || b[19]!=s->p.tag)return false;
        int n=snprintf((char*)line+i*J_LINE,J_LINE+1,
            "1,1,%010lu,%05u,%u,%03u,%010lu,%06d,%05u,%06lu,%09lu,%u,%010lu\n",
            (unsigned long)s->p.id,w->completed,i,b[18],(unsigned long)get32(b+2),
            (int)(int16_t)get16(b+6),get16(b+8),(unsigned long)(get32(b+10)&0xffffffu),
            (unsigned long)get32(b+13),b[19],(unsigned long)w->crc);
        if(n!=J_LINE)return false;
    }
    return true;
}
static bool decode(uint32_t id,unsigned tag,uint8_t data[200],uint32_t *crc){
    const unsigned width[13]={1,1,10,5,1,3,10,6,5,6,9,1,10};
    unsigned at=0;
    for(unsigned i=0;i<10;i++){
        uint32_t v[13]={0};
        for(unsigned c=0;c<13;c++){
            bool neg=c==7 && line[at]=='-';
            if(neg)at++;
            for(unsigned k=neg?1:0;k<width[c];k++){
                unsigned d=(unsigned)(line[at++]-'0');
                if(d>9 || v[c]>(UINT32_MAX-d)/10u)return false;
                v[c]=v[c]*10u+d;
            }
            if(neg)v[c]=0u-v[c];
            if(line[at++]!=(c==12?'\n':','))return false;
        }
        if(v[0]!=1 || v[1]!=1 || v[2]!=id || !v[3] || v[3]>65535 || v[4]!=i ||
           v[5]>255 || (int32_t)v[7]<-4000 || (int32_t)v[7]>8500 || v[8]>10000 ||
           v[9]<30000 || v[9]>110000 || !v[10] || v[10]>110000000 || v[11]!=tag ||
           (i && (*crc!=v[12] || v[3]!=get16(data))))return false;
        *crc=v[12];uint8_t *b=data+i*20;
        set16(b,v[3]);set32(b+2,v[6]);set16(b+6,v[7]);set16(b+8,v[8]);
        memcpy(b+10,&v[9],3);set32(b+13,v[10]);b[17]=i;b[18]=v[5];b[19]=tag;
    }
    return at==J_BYTES && badge_crc32(data,200)==*crc;
}
static unsigned read_file(read_req_t q,uint8_t out[108]){
    char name[36];UINT got=0;
    snprintf(name,sizeof name,"1:/J%07lX/PLAN.BIN",(unsigned long)q.id);
    if(f_open(&file,name,FA_READ)!=FR_OK)return LOST;
    bool ok=f_size(&file)==20 && f_read(&file,verify,20,&got)==FR_OK && got==20;
    if(f_close(&file)!=FR_OK || !ok || memcmp(verify,"J017",4) || get32(verify+4)!=q.id ||
       badge_crc32(verify,16)!=get32(verify+16))return INVALID;
    plan_t p={q.id,get32(verify+8),verify[12],verify[13],verify[14],verify[15]};
    if(!valid_plan(p) || q.segment>segments(p))return BAD_INPUT;
    out[0]=q.segment;out[1]=q.order;out[2]=q.part;
    if(!q.segment){memcpy(out+8,verify,20);return 0;}
    path(name,sizeof name,q.id,q.segment);
    if(f_open(&file,name,FA_READ)!=FR_OK)return LOST;
    unsigned n=f_size(&file)/J_BYTES,partial=f_size(&file)%J_BYTES;
    ok=n<=p.goal && q.order<=n;
    out[3]=(uint8_t)n;
    if(ok && q.order)ok=f_lseek(&file,(q.order-1u)*J_BYTES)==FR_OK &&
        f_read(&file,line,J_BYTES,&got)==FR_OK && got==J_BYTES;
    if(f_close(&file)!=FR_OK || !ok)return IO_FAIL;
    if(!q.order){out[4]=is501(p,q.segment)?2:1;out[5]=p.tag;out[6]=partial!=0;return 0;}
    uint8_t raw[200];uint32_t crc=0;
    if(!decode(q.id,p.tag,raw,&crc))return INVALID;
    set32(out+4,crc);memcpy(out+8,raw+100*q.part,100);
    return 0;
}
static void service_read(bool idle){
    uint32_t f=rtos_enter_critical();
    if(mail.state!=1){rtos_exit_critical(f);return;}
    read_req_t q=mail.q;mail.state=2;rtos_exit_critical(f);
    uint8_t buf[108]={0};unsigned err=BUSY;
    uint32_t epoch=card_change_count();
    if(idle){
        err=NO_CARD;
        if(mount_job(epoch)){
            err=read_file(q,buf);
            if(!unmount_job(true,epoch))err=IO_FAIL;
        }
    }
    f=rtos_enter_critical();
    if(mail.state==2){memcpy(mail.body,buf,sizeof buf);mail.err=err;mail.state=3;}
    else mail.state=0;
    rtos_exit_critical(f);
}
static unsigned fetch(read_req_t q,uint8_t *out){
    if(!q.id || q.id>0x0fffffffu || q.part>1 || q.segment>96 || q.order>J_MAX || (!q.segment && q.order))return BAD_INPUT;
    uint32_t f=rtos_enter_critical();
    if(mail.state || active(shared.state) || !can_read){rtos_exit_critical(f);return BUSY;}
    mail.q=q;mail.state=1;rtos_exit_critical(f);
    uint32_t t=rtos_get_time();
    for(;;){
        rtos_delay_milliseconds(10);
        f=rtos_enter_critical();
        if(mail.state==3){
            unsigned err=mail.err;memcpy(out,mail.body,108);mail.state=0;rtos_exit_critical(f);return err;
        }
        if((uint32_t)(rtos_get_time()-t)>1900u){
            mail.state=mail.state==2?4:0;rtos_exit_critical(f);return DELAY;
        }
        rtos_exit_critical(f);
    }
}
void job_reply(uint8_t d[192]){
    unsigned op=d[1],err=0;
    plan_t p={get32(d+4),get32(d+16),d[8],d[9],d[10],d[11]};
    read_req_t q={p.id,d[12],d[13],d[14]};
    if(memcmp(d+176,"INKJOB01",8) || op>3)err=BAD_INPUT;
    uint32_t f=rtos_enter_critical();
    if(!err && op==1){
        if(!valid_plan(p))err=BAD_INPUT;
        else if(p.id==shared.p.id){
            if(shared.p.start!=p.start || shared.p.hp!=p.hp || shared.p.goal!=p.goal ||
               shared.p.repeat!=p.repeat || shared.p.tag!=p.tag)err=EXISTS;
        }else if(active(shared.state) || mail.state)err=BUSY;
        else if(!shared.card)err=NO_CARD;
        else if(!shared.usb && !scan_power_ok(false,shared.mv))err=LOW;
        else if(!shared.ready)err=BUSY;
        else{
            shared.p=p;shared.state=JOB_QUEUED;shared.ready=0;shared.reason=0;
            shared.total=shared.discarded=shared.segment=shared.count=0;
            cancelled=false;
        }
    }else if(!err && op==2){
        if(!p.id || p.id!=shared.p.id)err=LOST;
        else if(active(shared.state))cancelled=true;
    }
    status_t s=shared;
    rtos_exit_critical(f);
    memset(d,0,192);
    if(!err && op==3)err=fetch(q,d+32);
    d[0]='J';d[1]=err;d[2]=op;d[3]=s.state;
    set32(d+4,op==3?q.id:s.p.id);d[8]=s.p.hp;d[9]=s.p.goal;d[10]=s.p.repeat;d[11]=s.p.tag;
    d[12]=s.segment;d[13]=s.count;d[14]=s.reason;d[15]=s.ready;set32(d+16,s.p.start);
    set16(d+20,s.total);set16(d+22,s.discarded);set16(d+24,s.mv);d[26]=s.usb;d[27]=s.card;
    memcpy(d+176,"INKJOB01",8);d[184]=17;
}
static void terminal_state(unsigned err){
    owner.s.reason=err;
    owner.s.state=!err?JOB_DONE:err==STOPPED?JOB_CANCELLED:JOB_FAILED;
    if(owner.created && !owner.broken && same_card(owner.epoch) && !seal_job() && !err){
        owner.s.state=JOB_FAILED;owner.s.reason=IO_FAIL;
    }
    publish();
}
static void counts(const inference_t *r){
    if(r->rejected>=owner.last_drop)owner.s.discarded+=r->rejected-owner.last_drop;
    owner.last_drop=r->rejected;
}
bool job_record(const inference_t *r,const hp_wire_t *w){
    status_t *s=&owner.s;bool ok=false;
    if(s->state!=JOB_RUNNING || r->complete!=s->count+1 || !encode(w))goto failed;
    if(!mount_job(owner.epoch))goto failed;
    char name[36];path(name,sizeof name,s->p.id,s->segment);
    ok=append_checked(name,line,J_BYTES,s->count*J_BYTES);
    if(!unmount_job(ok,owner.epoch))goto failed;
    s->count++;s->total++;counts(r);publish();return true;
failed:
    owner.broken=true;return false;
}
void job_finish(inference_t *r){
    status_t *s=&owner.s;if(s->state!=JOB_RUNNING)return;
    counts(r);
    unsigned err=owner.broken?IO_FAIL:!same_card(owner.epoch)?NO_CARD:
        r->state==AI_POWER?LOW:r->state==AI_CANCEL?STOPPED:
        r->state!=AI_CAPTURED?SENSOR_FAIL:!s->count || s->count!=r->complete?INVALID:0;
    if(!err && s->segment<segments(s->p)){
        s->state=JOB_REST;publish();
    }else terminal_state(err);
    r->job_error=s->reason;r->complete=s->count;
    if(s->reason && r->state==AI_CAPTURED)r->state=AI_INCOMPLETE;
}
/* Executed only by the UI task, outside any rendering or SD read group. */
unsigned job_tick(bool idle,bool usb,unsigned mv,inference_t *r){
    bool card=card_present(),power=scan_power_ok(usb,mv);
    uint32_t f=rtos_enter_critical();
    shared.mv=mv;shared.usb=usb;shared.card=card;
    shared.ready=idle && !active(shared.state) && card && power;
    can_read=idle && !active(shared.state) && card && power;
    status_t s=shared;bool stop=cancelled;
    rtos_exit_critical(f);
    if(!active(s.state)){service_read(idle && power && card);return J_WAIT;}
    if(s.state==JOB_QUEUED){
        memset(&owner,0,sizeof owner);owner.epoch=card_change_count();owner.since=rtos_get_time();
    }
    owner.s=s;
    if(s.state==JOB_RUNNING){
        if(!same_card(owner.epoch)){owner.broken=true;job_cancel();}
        return J_WAIT;
    }
    unsigned err=stop?STOPPED:!power?LOW:!same_card(owner.epoch)?NO_CARD:0;
    if(!err && s.state==JOB_QUEUED){
        err=!idle?BUSY:create_plan();owner.created=!err;
    }
    if(!err && s.state==JOB_REST && !idle){
        if((uint32_t)(rtos_get_time()-owner.since)<172800000u)return J_WAIT;
        err=ABORTED;
    }
    if(err){terminal_state(err);return J_END;}
    owner.s.segment++;owner.s.count=0;owner.last_drop=0;
    owner.s.state=JOB_RUNNING;
    *r=(inference_t){.state=AI_WAIT,.capture_goal=s.p.goal,.capture_tag=s.p.tag,
        .profile501=is501(s.p,owner.s.segment),.offline=true,
        .batch_no=owner.s.segment,.batch_total=(uint8_t)segments(s.p)};
    publish();return J_BEGIN;
}
