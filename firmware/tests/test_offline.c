#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <unistd.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "../project/ap/offline.c"
static FILE *fp;
static unsigned tick,epoch,locked;
static bool card=true,short_write;
static uint8_t packet[192];
static inference_t r;
static hp_wire_t rec;
uint32_t rtos_enter_critical(void){assert(!locked++);return 0;}
void rtos_exit_critical(uint32_t f){assert(!f && locked--==1);}
unsigned rtos_get_time(void){return tick;}
void rtos_delay_milliseconds(unsigned n){tick+=n;service_read(true);}
bool card_present(void){return card;}
uint32_t card_change_count(void){return epoch;}
bool card_start(void){return card;}
bool card_sync(void){return card;}
void card_stop(void){assert(!fp);}
FRESULT f_mount(FATFS *f,const char *p,int n){(void)f;(void)p;(void)n;return FR_OK;}
FRESULT f_mkdir(const char *p){return mkdir(p+3,0700)?FR_EXIST:FR_OK;}
FRESULT f_open(FIL *f,const char *p,int mode){
    assert(!fp);f->pos=0;
    fp=fopen(p+3, mode&FA_CREATE_NEW?"wbx":mode&FA_WRITE?"r+b":"rb");
    return fp?FR_OK:FR_NO_FILE;
}
FRESULT f_close(FIL *f){(void)f;assert(fp && !fclose(fp));fp=NULL;return FR_OK;}
FRESULT f_sync(FIL *f){(void)f;return fflush(fp)?FR_DISK_ERR:FR_OK;}
FRESULT f_lseek(FIL *f,FSIZE_t n){f->pos=n;return fseek(fp,n,SEEK_SET)?FR_DISK_ERR:FR_OK;}
FSIZE_t mock_size(void){struct stat st;assert(!fstat(fileno(fp),&st));return st.st_size;}
FRESULT f_read(FIL *f,void *p,UINT n,UINT *got){(void)f;*got=fread(p,1,n,fp);return FR_OK;}
FRESULT f_write(FIL *f,const void *p,UINT n,UINT *got){(void)f;*got=fwrite(p,1,n-short_write,fp);return FR_OK;}
static unsigned request(unsigned op,unsigned id,unsigned hp,unsigned goal,unsigned seg,unsigned num,unsigned half){
    memset(packet,0,sizeof packet);packet[0]='J';packet[1]=op;
    set32(packet+4,id);set32(packet+16,1700000000);
    packet[8]=hp;packet[9]=goal;packet[10]=1;
    packet[12]=seg;packet[13]=num;packet[14]=half;
    memcpy(packet+176,"INKJOB01",8);job_reply(packet);
    assert(packet[0]=='J' && packet[2]==op && packet[184]==17);return packet[1];
}
static unsigned submit(unsigned id,unsigned hp,unsigned n){return request(1,id,hp,n,0,0,0);}
static bool capture(void){
    rec.completed=++r.complete;
    for(unsigned i=0;i<10;i++){
        uint8_t *b=rec.rows[i];
        set16(b,rec.completed);set32(b+2,tick+i*700);
        set16(b+6,i?2134:-34);set16(b+8,5300);set32(b+10,100123);
        set32(b+13,92812345+i);b[17]=i;b[18]=0xb0;b[19]=0;
    }
    rec.crc=badge_crc32(rec.rows,200);
    return job_record(&r,&rec);
}
int main(void){
    char tmp[]="/tmp/ink-offline-XXXXXX";assert(mkdtemp(tmp) && !chdir(tmp));
    assert(!scan_power_ok(false,3399) && scan_power_ok(false,3400));
    job_tick(true,false,3300,&r);assert(submit(1,1,1)==LOW);
    card=false;job_tick(true,true,0,&r);assert(submit(1,1,1)==NO_CARD);
    card=true;job_tick(true,true,0,&r);
    assert(submit(1,4,5)==BAD_INPUT && submit(1,1,61)==BAD_INPUT);
    assert(!submit(1,3,2) && !submit(1,3,2) && submit(2,1,1)==BUSY);
    assert(job_tick(true,true,3800,&r)==J_BEGIN && r.offline && !r.profile501);
    tick=90000;job_tick(false,false,3700,&r);
    assert(job_busy() && !job_cancelled() && capture() && capture());
    r.state=AI_CAPTURED;job_finish(&r);assert(shared.state==JOB_REST);
    assert(job_tick(false,false,3600,&r)==J_WAIT && job_busy());
    assert(job_tick(true,false,3600,&r)==J_BEGIN && r.profile501 && r.batch_no==2);
    assert(capture() && capture());r.state=AI_CAPTURED;job_finish(&r);
    assert(!job_busy() && shared.total==4 && shared.state==JOB_DONE);
    job_tick(true,false,3600,&r);
    assert(!request(3,1,0,0,0,0,0) && !memcmp(packet+40,"J017",4));
    assert(!request(3,1,0,0,2,0,0) && packet[35]==2 && packet[36]==2);
    for(unsigned i=0;i<2;i++)assert(!request(3,1,0,0,2,2,i) &&
      !memcmp(packet+40,(uint8_t*)rec.rows+100*i,100) && get32(packet+36)==rec.crc);
    assert(!submit(2,1,200) && job_tick(true,false,3500,&r)==J_BEGIN);
    assert(capture());job_tick(false,false,3390,&r);
    r.state=AI_POWER;job_finish(&r);
    assert(!job_busy() && shared.reason==LOW && shared.total==1);
    job_tick(true,true,0,&r);assert(!request(3,2,0,0,1,1,1));
    assert(!submit(1,1,5) && job_tick(true,true,0,&r)==J_END && shared.reason==EXISTS);
    job_tick(true,true,0,&r);assert(!submit(3,1,3) && job_tick(true,true,0,&r)==J_BEGIN);
    assert(capture());short_write=true;assert(!capture());job_finish(&r);short_write=false;
    assert(shared.total==1 && shared.reason==IO_FAIL);
    job_tick(true,true,0,&r);assert(!request(3,3,0,0,1,0,0) && packet[35]==1 && packet[38]);
    assert(!submit(4,1,1) && !request(2,4,0,0,0,0,0));
    assert(job_tick(true,true,0,&r)==J_END && shared.state==JOB_CANCELLED);
    job_tick(true,true,0,&r);assert(!submit(5,1,1) && job_tick(true,true,0,&r)==J_BEGIN);
    epoch++;job_tick(false,true,0,&r);assert(job_cancelled());job_finish(&r);
    assert(shared.state==JOB_FAILED);
    fp=fopen("J0000001/B002.CSV","r+b");assert(fp);fputc('9',fp);fclose(fp);fp=NULL;
    job_tick(true,true,0,&r);assert(request(3,1,0,0,2,1,0)==INVALID);
    puts("PASS offline USB detach, 90s no host, HP354+501, low power 3390, verified TF, duplicate, cancel, swap, short write, corruption");
}
