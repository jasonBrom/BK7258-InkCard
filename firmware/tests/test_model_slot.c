/* The real staging and USB protocol run over a small emulated TF card.
 * INK_LINK mode also speaks 192-byte frames to the Windows Go integration test. */
#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "air_usb.h"
#include "monitor.h"
#include "storage.h"
#include "ff.h"
#include "icl_test.inc"
#include "lab_model.h"

#define FILES 24
#define TARGET "1:/GASMODEL.BIN"
#define BACKUP "1:/GASMODEL.OLD"
typedef struct { char name[20]; unsigned size; unsigned char b[2200]; } file_t;
static file_t card[FILES];
static int current=-1,fail,power,mounted;
static uint32_t tick=0xfffff030u,epoch=42;
static unsigned saves;
static FATFS *mock_disk;
static unsigned count_checks;
static inference_t hp;
static int find(const char *p){for(int i=0;i<FILES;i++)if(!strcmp(card[i].name,p))return i;return -1;}
static int create(const char *p)
{
    assert(strlen(p)<20 && find(p)<0);
    int i=find("");assert(i>=0);memset(&card[i],0,sizeof card[i]);strcpy(card[i].name,p);return i;
}
static void seed(void)
{
    memset(card,0,sizeof card);
    const char *f[]={TARGET,BACKUP,"1:/BOSCH.BIN","1:/AIR2.CSV"};
    for(int i=0;i<4;i++){
        int k=create(f[i]);card[k].size=10;memset(card[k].b,21+i,10);
    }
}
static void untouched(void)
{
    assert(find("1:/AIR2.CSV")>=0 && card[find("1:/AIR2.CSV")].b[0]==24);
    assert(find("1:/BOSCH.BIN")>=0 && card[find("1:/BOSCH.BIN")].b[0]==23);
    assert(!power && !mounted && current<0);
}
static int old_exists(void)
{
    for(int i=0;i<FILES;i++)if(card[i].name[0] && card[i].size==10 && card[i].b[0]==21)return 1;
    return 0;
}
unsigned rtos_get_time(void){return tick;}
uint32_t rtos_enter_critical(void){return 0;}
void rtos_exit_critical(uint32_t f){assert(!f);}
bool monitor_get(env_report_t *out)
{
    *out=(env_report_t){.env={true,GAS_VALID,-135,5567,101240,56789},.serial=250,.published=345681,
        .filtered=true,.index10=1551,.ppb=1240,.q={.valid=true,.accuracy=3,.stabilized=true,.run_in=true,
        .eco2=true,.eco2_ppm=777,.eco2_accuracy=2,.iaq10=1560,.tvoc=true,.tvoc_accuracy=2,.tvoc_ppb=1288}};
    return true;
}
bool card_present(void){return true;}
uint32_t card_change_count(void){return epoch;}
bool card_start(void){assert(!power);power=1;return true;}
void card_stop(void){assert(power);power=0;}
bool board_level(unsigned pin){assert(pin==PIN_USB_PRESENT_N);return false;}
bool card_sync(void){assert(power);return fail!=6;}
FSIZE_t mock_size(void){assert(current>=0);return card[current].size;}
FRESULT f_mount(FATFS *fs,const char *path,int now)
{
    assert(power && !strcmp(path,"1:"));(void)now;mounted=fs!=NULL;
    mock_disk=fs;
    if(fs)*fs=(FATFS){.free_clst=(fail>=11 && fail<=15)?0u:540u,
        .n_fatent=100002,.csize=8,.ssize=512,.fs_type=3};
    if(fs && fail==16)*fs=(FATFS){.free_clst=0xffffffffu,
        .n_fatent=5103,.csize=4,.ssize=512,.fs_type=2};
    return mounted && fail==1?FR_DISK_ERR:FR_OK;
}
FRESULT f_getfree(const char *path,DWORD *n,FATFS **dest)
{
    assert(mounted && mock_disk && !strcmp(path,"1:"));
    if(fail>=11 && fail<=15)assert(mock_disk->free_clst==0xffffffffu);
    ++count_checks;
    *dest=mock_disk;
    if(fail==13)return FR_DISK_ERR;
    if(fail==14)++epoch;
    *n=mock_disk->free_clst=(fail==12 || fail==16)?0:fail==15?100001:540;
    return FR_OK;
}
FRESULT f_stat(const char *name,FILINFO *info)
{
    assert(mounted);int n=find(name);if(n<0)return FR_NO_FILE;
    info->fsize=card[n].size;info->fattrib=0;return FR_OK;
}
FRESULT f_open(FIL *f,const char *name,int mode)
{
    assert(current<0 && mounted);int i=find(name);f->pos=0;
    if(mode&FA_CREATE_NEW){
        if(fail==2 || i>=0)return FR_DISK_ERR;
        i=create(name);
    }
    if(i<0)return FR_NO_FILE;
    current=i;return FR_OK;
}
FRESULT f_close(FIL *f){(void)f;assert(current>=0);current=-1;return FR_OK;}
FRESULT f_write(FIL *f,const void *b,UINT n,UINT *done)
{
    assert(current>=0 && n<=sizeof card[current].b);
    if(fail==3)n--;
    assert(f->pos+n<=sizeof card[current].b && n<=256);
    memcpy(card[current].b+f->pos,b,n);*done=n;f->pos+=n;card[current].size=f->pos;
    if(fail==8)++epoch;
    return FR_OK;
}
FRESULT f_read(FIL *f,void *b,UINT n,UINT *done)
{
    assert(current>=0 && f->pos+n<=card[current].size);
    memcpy(b,card[current].b+f->pos,n);
    if(fail==4 || (fail==9 && current==find(TARGET)))((uint8_t *)b)[0]^=1;
    *done=n;f->pos+=n;return FR_OK;
}
FRESULT f_sync(FIL *f){(void)f;return fail==5?FR_DISK_ERR:FR_OK;}
FRESULT f_rename(const char *a,const char *b)
{
    assert(mounted && current<0 && strlen(b)<20);
    int k=find(a);
    if(k<0 || find(b)>=0 || (fail==7 && strstr(a,".TMP")) || (fail==10&&!strcmp(a,TARGET)))return FR_DISK_ERR;
    strcpy(card[k].name,b);return FR_OK;
}
FRESULT f_unlink(const char *p)
{
    assert(mounted && current<0 && strstr(p,".TMP"));int n=find(p);
    if(n<0)return FR_NO_FILE;
    memset(&card[n],0,sizeof card[n]);return FR_OK;
}
/* Actual BSEC and parameter parsing are independently covered by test_inference.c. */
bool inference_probe(const uint8_t *b,unsigned size,uint32_t *id){
    (void)lab_choose;
    if((size!=LAB_SIZE || !lab_valid_body(b)) && (size!=2141 || memcmp(b,"ICM3",4)))return false;
    *id=badge_crc32(b,size-4);return lab_u32(b+size-4)==*id;
}
static uint8_t write_model(const uint8_t *p,unsigned len,uint32_t id,uint32_t e){
    saves++;return storage_install_model(p,len,id,e);
}
static void capture_fixture(void){
    hp_run_t r;
    assert(hp.capture_goal==2 && hp_start(&r,1,1,1,hp.capture_tag));
    hp_sample_t p={.pa=101325,.ohms=1300000,.temp=2500,.rh=4300,.adc=401,.valid=true,.flags=0xb0};
    uint32_t ms=0xffffc010u;
    uint8_t idx=201;
    for(int k=0;k<7;k++){
        bool complete=false;
        for(int step=0;step<10;step++){
            ms+=140u*hp_multiplier[step];idx+=hp_multiplier[step];
            hp_sample_t q=p;q.ms=ms;q.meas=idx;q.step=step;q.ohms+=100*step+k;
            if(step==3){
                if(k==0)q.step=4;
                if(k==1)q.flags=0xa0;
                if(k==2)q.adc=1023;
                if(k==3)q.pa=5000;
                if(k==4)q.meas++;
            }
            complete=hp_accept(&r,q);
        }
        assert(complete==(k>=5));
        if(complete){
            hp.state=k==6?AI_CAPTURED:AI_ACTIVE;
            hp.rejected=r.dropped;hp.complete=r.accepted;
            memcpy(hp.reasons,r.reasons,sizeof hp.reasons);
            air_usb_record(&hp,&r.feed);
        }
    }
    for(int i=0;i<HP_REASONS;i++)assert(r.reasons[i]==1);
    assert(r.dropped==5 && r.accepted==2);
}
static void foreground(bool idle,bool present)
{
    tick+=475;
    if(air_usb_model_tick(idle,present,epoch,write_model))idle=false;
    if(air_usb_poll(idle,&hp)){
        memset(&hp,0,sizeof hp);
        air_usb_setup(&hp);
        capture_fixture();
    }
}
static uint8_t f[192];
static int request(unsigned op,unsigned pos,uint32_t nonce)
{
    uint32_t id=lab_u32(icl_test+352);
    memset(f,0,sizeof f);f[0]='A';f[1]=(uint8_t)op;f[2]='M';f[3]='3';
    memcpy(f+4,&nonce,4);f[8]=100;f[9]=1;f[10]=(uint8_t)pos;f[11]=(uint8_t)(pos>>8);
    memcpy(f+12,&id,4);
    if(op==10&&pos<356)memcpy(f+16,icl_test+pos,356-pos<176?356-pos:176);
    air_usb_reply(f,true);return f[1];
}
int main(int argc,char **argv)
{
    (void)argv;
    uint32_t id=lab_u32(icl_test+352);
    foreground(true,true);
    if(argc>1){
        seed();
        if(!strcmp(argv[1],"full"))fail=16;
        for(;;){
            for(int i=0;i<192;i++){
                unsigned a=0;
                if(scanf("%2x",&a)!=1){
                    untouched();
                    if(fail==16)assert(old_exists() && count_checks==1 && saves==1);
                    return 0;
                }
                f[i]=(uint8_t)a;
            }
            foreground(true,true);
            air_usb_reply(f,true);
            for(int i=0;i<192;i++)printf("%02x",f[i]);
            puts("");fflush(stdout);
        }
    }
    for(fail=1;fail<=10;fail++){
        seed();assert(storage_install_model(icl_test,sizeof icl_test,id,epoch)==6);
        untouched();assert(old_exists());
    }
    for(fail=11;fail<=15;fail++){
        seed();count_checks=0;
        assert(storage_install_model(icl_test,sizeof icl_test,id,epoch)==(fail==11?0:6));
        assert(count_checks==1 && old_exists());untouched();
        if(fail!=11)assert(card[find(TARGET)].b[0]==21);
    }
    puts("PASS stale FSInfo, full media, failing recount, card change and invalid free count");
    fail=0;seed();foreground(true,true);
    f[0]='A';f[1]=2;f[2]=2;f[3]=3;f[4]=42;
    air_usb_reply(f,true);assert(!f[1]);foreground(true,true);
    memset(f,0,sizeof f);f[0]='A';f[1]=3;f[3]=1;f[4]=42;
    air_usb_reply(f,true);
    assert(f[1]==0 && f[15]==1 && f[18]==5 && f[20]==6 && f[128]=='Q' && f[129]=='1');
    for(int i=0;i<5;i++)assert(f[130+2*i]==1);
    memset(&hp,0,sizeof hp);foreground(true,true);
    assert(!request(8,0,0)&&f[19]==3&&f[24]==2&&f[25]==1&&lab_u32(f+20)==777&&lab_u32(f+32)==250);
    assert(f[104]==1 && f[105]==93 && (int16_t)(f[106]+256u*f[107])==-135 && lab_u32(f+112)==101240 &&
        f[118]==3 && f[119]==2 && lab_u32(f+120)==1288 && lab_u32(f+124)==1240 &&
        lab_u32(f+128)==56789 && lab_u32(f+132)==345681);
    assert(request(9,0,0)==2);
    foreground(false,true);assert(request(9,0,55)==1);
    foreground(true,false);assert(request(9,0,55)==8);
    foreground(true,true);assert(!request(9,0,55));
    assert(request(10,0,56)==3 && request(10,3,55)==4 && request(11,356,55)==4);
    assert(!request(10,0,55));++epoch;foreground(true,true);assert(request(12,0,55)==7 && saves==0);
    assert(!request(9,0,56));tick+=18001;foreground(true,true);assert(request(12,0,56)==7);
    assert(!request(9,0,57));assert(!request(13,0,57));foreground(true,true);
    assert(!request(9,0,58));
    for(unsigned p=0;p<356;p+=176){assert(!request(10,p,58));foreground(true,true);}
    assert(!request(11,356,58));foreground(false,true);assert(!saves);
    foreground(true,true);assert(!request(9,0,59));
    for(unsigned p=0;p<356;p+=176){assert(!request(10,p,59));foreground(true,true);}
    assert(!request(11,356,59));foreground(true,true);assert(saves==1);
    assert(!request(12,0,59)&&f[3]==4&&lab_u32(f+28)==id&&f[26]==2&&f[27]==2);
    assert(!memcmp(card[find(TARGET)].b,icl_test,356)&&card[find(BACKUP)].b[0]==21);
    untouched();
    puts("PASS USB extension, eCO2, nonce, offset, deadline, epoch, cancel, key race, readback, ten TF faults, prior model retained and logs unchanged");
    return 0;
}
