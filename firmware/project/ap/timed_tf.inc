/* Foreground owner of the timed HP-354 archive. No SD I/O while heating.
 * Write only into a freshly created nonce directory. Publish raw last. */
#include "ff.h"
#include "badge_core.h"
#include <os/mem.h>
#include <string.h>
#include "timed_json.h"

enum { T_RAW=204800, T_LABEL=2048, T_WIRE=HP_POINTS*HP_BLOCK };
static struct {
    timed_meta_t meta;
    uint8_t *rows;
    unsigned used,epoch;
    bool present;
} archive;
static void timed_discard(void)
{
    if(archive.rows)psram_free(archive.rows);
    archive.rows=NULL;
}
static void timed_begin(void)
{
    timed_discard();
    archive.used=0;
    air_usb_metadata(&archive.meta);
    archive.epoch=card_change_count();
    archive.present=card_present();
    archive.rows=psram_malloc(AI_HALF_HOUR*T_WIRE);
}
static void timed_append(const hp_wire_t *wire)
{
    if(!archive.rows || archive.used>=AI_HALF_HOUR || !wire || wire->crc!=badge_crc32(wire->rows,T_WIRE))return;
    memcpy(archive.rows+T_WIRE*archive.used++,wire->rows,T_WIRE);
}
static uint32_t timed_u32(const uint8_t *s){uint32_t x;memcpy(&x,s,4);return x;}
static uint16_t timed_u16(const uint8_t *s){uint16_t x;memcpy(&x,s,2);return x;}
static void timed_decimal(char dest[16],int x)
{
    unsigned v=x<0?(unsigned)-x:(unsigned)x;
    int n=snprintf(dest,16,"%s%u.%02u",x<0?"-":"",v/100,v%100);
    if(dest[n-1]=='0')dest[--n]=0;
    if(dest[n-1]=='0')dest[n-2]=0;
}
static unsigned timed_raw(char *out)
{
    timed_meta_t *m=&archive.meta;
    int n=snprintf(out,T_RAW,timed_head,m->iso);
    if(n<=0 || n>=T_RAW)return 0;
    uint32_t prev=0;
    for(unsigned i=0;i<archive.used*HP_POINTS;i++){
        const uint8_t *p=archive.rows+i*HP_BLOCK;
        char c[16],rh[16],pa[16];
        uint32_t ms=timed_u32(p+2);
        if((i && ms<=prev) || p[17]!=i%HP_POINTS)return 0;
        prev=ms;
        timed_decimal(c,(int16_t)timed_u16(p+6));
        timed_decimal(rh,timed_u16(p+8));
        timed_decimal(pa,timed_u32(p+10)&0xffffffu);
        int len=snprintf(out+n,T_RAW-n,"%s[0,%lu,%lu,0,%s,%s,%s,%lu,%u,1,1,%u,0]",
            i?",":"",(unsigned long)m->sensor,(unsigned long)ms,c,pa,rh,
            (unsigned long)timed_u32(p+13),p[17],p[19]);
        if(len<=0 || len>=T_RAW-n)return 0;
        n+=len;
    }
    int len=snprintf(out+n,T_RAW-n,timed_tail,(unsigned long)m->board,m->raw_version==13?13u:12u,(unsigned long)m->board,(unsigned long)m->nonce);
    return len>0 && len<T_RAW-n?(unsigned)(n+len):0;
}
/* Match encoding/json quoting for the desktop's bounded channel names. */
static unsigned timed_labels(char *out)
{
    timed_meta_t *m=&archive.meta;
    int n=snprintf(out,T_LABEL,"{\"labelInfoHeader\":{\"boardId\":\"%lu\",\"counterPowerOnOff\":1,\"firmwareVersion\":\"3.0.12\",\"seedPowerOnOff\":\"%08lx%08lx\"},\"labelInformation\":[",
        (unsigned long)m->board,(unsigned long)m->board,(unsigned long)m->nonce);
    if(n<=0 || n>=T_LABEL)return 0;
    for(unsigned i=0;i<4;i++){
        char escaped[181],*d=escaped;
        for(const char *s=m->names[i];*s;s++){
            if(*s=='<' || *s=='>' || *s=='&'){snprintf(d,7,"\\u%04x",(unsigned char)*s);d+=6;}
            else{if(*s=='\\' || *s=='"')*d++='\\';*d++=*s;}
        }
        *d=0;
        int len=snprintf(out+n,T_LABEL-n,"%s{\"labelDescription\":\"InkCard · %s\",\"labelName\":\"%s\",\"labelTag\":%u}",i?",":"",escaped,escaped,i);
        if(len<=0 || len>=T_LABEL-n)return 0;
        n+=len;
    }
    if(n+3>T_LABEL)return 0;
    memcpy(out+n,"]}",3);
    return n+2;
}
static bool timed_card(void)
{
    return archive.present && card_present() && card_change_count()==archive.epoch && !board_level(PIN_USB_PRESENT_N);
}
static bool timed_file(const char *path,const char *data,unsigned n,bool write)
{
    static FIL file;
    if(!timed_card() || f_open(&file,path,write?(FA_WRITE|FA_CREATE_NEW):FA_READ)!=FR_OK)return false;
    bool ok=write || f_size(&file)==n;
    uint8_t buf[256];
    for(unsigned at=0;ok && at<n;at+=sizeof buf){
        UINT got=0,want=n-at>sizeof buf?sizeof buf:n-at;
        if(write)ok=timed_card() && f_write(&file,data+at,want,&got)==FR_OK && want==got;
        else ok=timed_card() && f_read(&file,buf,want,&got)==FR_OK && got==want && !memcmp(buf,data+at,want);
    }
    if(ok && write)ok=timed_card() && f_sync(&file)==FR_OK;
    if(f_close(&file)!=FR_OK)return false;
    return ok && timed_card() && (!write || card_sync());
}
static unsigned timed_publish(const char *raw,const char *labels,const timed_result_t *v)
{
    static const char *const folders[]={"1:/LABTEST","1:/LABTRAIN","1:/LABHOLD","1:/LABOTHER"};
    const timed_meta_t *m=&archive.meta;
    const char *base=folders[m->role];
    static char dir[32],tmp[48],dest[150],stem[125];
    FRESULT r=f_mkdir(base);
    if(r!=FR_OK && r!=FR_EXIST)return 4;
    snprintf(dir,sizeof dir,"%s/%08lX",base,(unsigned long)m->nonce);
    if(!timed_card() || f_mkdir(dir)!=FR_OK)return 5;
    char when[17];
    memcpy(when,m->iso,16);
    when[4]=when[7]=when[10]=when[13]='_';when[16]=0;
    snprintf(stem,sizeof stem,"%s/%s_Board_%lu_PowerOnOff_1_%08lx%08lx_File_1",dir,when,
        (unsigned long)m->board,(unsigned long)m->board,(unsigned long)m->nonce);
    for(unsigned i=0;i<2;i++){
        const char *p=i?raw:labels;
        unsigned n=i?v->raw_size:v->label_size;
        snprintf(tmp,sizeof tmp,"%s/%u.TMP",dir,i);
        snprintf(dest,sizeof dest,"%s.%s",stem,i?"bmerawdata":"bmelabelinfo");
        if(!timed_file(tmp,p,n,true))return 6;
        if(!timed_file(tmp,p,n,false))return 7;
        if(!timed_card() || f_rename(tmp,dest)!=FR_OK || !card_sync())return 8;
        if(!timed_file(dest,p,n,false))return 9;
    }
    return 1;
}
static void timed_end(const inference_t *r)
{
    timed_result_t v={.status=2};
    if(r->state==AI_CAPTURED && archive.used && archive.used==r->complete){
        char *data=psram_malloc(T_RAW+T_LABEL);
        if(data){
            char *labels=data+T_RAW;
            v.raw_size=timed_raw(data);v.label_size=timed_labels(labels);
            if(v.raw_size && v.label_size){
                v.raw_crc=badge_crc32(data,v.raw_size);v.label_crc=badge_crc32(labels,v.label_size);
                v.status=3;
                if(timed_card() && card_start()){
                    static FATFS fs;
                    if(f_mount(&fs,"1:",1)==FR_OK && timed_card())
                        v.status=timed_publish(data,labels,&v);
                    if(f_mount(NULL,"1:",0)!=FR_OK)v.status=10;
                    card_stop();
                }
            }
            psram_free(data);
        }
    }
    timed_discard();
    air_usb_stored(&v);
    BK_LOGI("ink","TF354=%u,%u,%u,%u,%u,%u\r\n",v.status,r->capture_ms,v.raw_size,v.raw_crc,v.label_size,v.label_crc);
}
