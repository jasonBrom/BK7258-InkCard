/* Only the application task accesses the SD bus. Keep the mount for
 * adjacent reads, never across an event loop boundary. */
#include "storage.h"
#include "inference.h"
#include "ff.h"
#include <stdio.h>
#include <string.h>
#include <limits.h>

static struct {
    FATFS fs;
    unsigned depth;
    uint32_t epoch;
    bool powered,ready;
} media;
void storage_read_begin(void)
{
    if(media.depth++)return;
    media.epoch=card_change_count();
    media.powered=card_start();
    media.ready=media.powered && f_mount(&media.fs,"1:",1)==FR_OK;
}
void storage_read_end(void)
{
    if(!media.depth || --media.depth)return;
    /* FatFs can register a work area even when a forced mount fails. */
    if(media.powered){
        f_mount(NULL,"1:",0);
        card_stop();
    }
    media.ready=media.powered=false;
}
static bool current_card(void)
{
    if(media.ready && (media.epoch!=card_change_count() || !card_present()))media.ready=false;
    return media.ready;
}

bool storage_ready(void){return media.depth && current_card();}

enum operation { SIZE_ONLY, READ_EXACT, READ_HEAD, WRITE_ALL, APPEND, PHOTO };
static int access_file(const char *name, enum operation op, void *buf, unsigned len)
{
    char path[20];
    if (!name || strlen(name)>12 || strpbrk(name,":/\\")) return -2;
    snprintf(path,sizeof path,"1:/%s",name);
    FIL fp;
    int result=-2;
    bool writing=op==WRITE_ALL || op==APPEND;
    if(writing && media.depth)return -2;
    storage_read_begin();
    if(!current_card())goto end;
    FRESULT r=f_open(&fp,path,writing ? FA_WRITE|(op==APPEND?FA_OPEN_ALWAYS:FA_CREATE_ALWAYS) : FA_READ);
    if (r!=FR_OK) {
        if (r==FR_NO_FILE) result=-1;
        goto end;
    }
    UINT n=0;
    if (op==SIZE_ONLY) {
        if (f_size(&fp)<=INT_MAX) result=(int)f_size(&fp);
    } else if (op==READ_HEAD) {
        if(f_size(&fp)<=INT_MAX && buf && len && len<=512u){
            UINT want=f_size(&fp)<len?(UINT)f_size(&fp):(UINT)len;
            if(!want || (f_read(&fp,buf,want,&n)==FR_OK && n==want))result=(int)f_size(&fp);
        }
    } else if (writing) {
        if (op==APPEND) r=f_lseek(&fp,f_size(&fp));
        if (r==FR_OK && f_write(&fp,buf,len,&n)==FR_OK && n==len && f_sync(&fp)==FR_OK)
            result=0;
    } else if (op==PHOTO) {
        uint8_t header[12];
        if (f_size(&fp)==len+12 && f_read(&fp,header,12,&n)==FR_OK && n==12 &&
            f_read(&fp,buf,len,&n)==FR_OK && image_valid(header,buf,n)) result=0;
    } else if (f_size(&fp)==len) {
        if(len==PHOTO_PACKED || (len==AI_OFFSET+AI_LIMIT+4 && (!strcmp(name,"GASMODEL.BIN") || !strcmp(name,"GASMODEL.OLD") || !strcmp(name,"BOSCH.BIN")))){
            unsigned pos=0;
            while(pos<len && current_card()){
                UINT unit=len==PHOTO_PACKED?8192u:256u;
                UINT want=len-pos>unit?unit:len-pos;
                if(f_read(&fp,(uint8_t*)buf+pos,want,&n)!=FR_OK || n!=want)break;
                pos+=want;
            }
            if(pos==len)result=0;
        } else if(f_read(&fp,buf,len,&n)==FR_OK && n==len)result=0;
    }
    if (f_close(&fp)!=FR_OK || (writing && !card_sync())) result=-2;
end:
    if(!current_card())result=-2;
    storage_read_end();
    return result;
}
int storage_head(const char *name,void *dst,unsigned cap){return access_file(name,READ_HEAD,dst,cap);}
int storage_size(const char *name) { return access_file(name,SIZE_ONLY,NULL,0); }
bool storage_read(const char *name,void *dst,unsigned len) { return access_file(name,READ_EXACT,dst,len)==0; }
bool storage_write(const char *name,const void *p,unsigned len) { return access_file(name,WRITE_ALL,(void *)p,len)==0; }
bool storage_add(const char *name,const void *p,unsigned len) { return access_file(name,APPEND,(void *)p,len)==0; }
bool photo_load(const char *name,uint8_t *frame) { return access_file(name,PHOTO,frame,BADGE_FB_SIZE)==0; }

/* Index by name, so an empty slot does not hide later photos. ID 0 is BADGE.BIN. */
unsigned photo_index(uint8_t *ids,unsigned cap)
{
    storage_read_begin();
    unsigned count=0;
    FIL fp;
    if(current_card()){
        for(unsigned i=0;i<=99 && count<cap && current_card();i++){
            char path[20]="1:/BADGE.BIN";
            if (i) snprintf(path,sizeof path,"1:/IMG%03u.BIN",i);
            FRESULT r=f_open(&fp,path,FA_READ);
            if (r==FR_NO_FILE) continue;
            if (r!=FR_OK) break;
            if (f_size(&fp)==PHOTO_LEGACY || f_size(&fp)==PHOTO_PACKED) ids[count++]=(uint8_t)i;
            if (f_close(&fp)!=FR_OK) break;
        }
    }
    if(!current_card())count=0;
    storage_read_end();
    return count;
}
