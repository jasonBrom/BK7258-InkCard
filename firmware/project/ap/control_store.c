/* File replacement on removable FAT32. The caller has already checked
 * type, slot and size. Do not touch another path or stale temporary files. */
#include "control.h"
#include "storage.h"
#include "ff.h"
#include <stdio.h>
#include <string.h>
static bool same(uint32_t epoch)
{
    return card_present() && card_change_count()==epoch;
}
static int file_state(const char *name)
{
    FILINFO meta;
    FRESULT r=f_stat(name,&meta);
    if(r==FR_NO_FILE)return 0;
    if(r!=FR_OK || (meta.fattrib&(AM_DIR|AM_RDO)))return -1;
    return 1;
}
static bool available(char *dest,char kind,uint32_t epoch)
{
    for(unsigned i=0;i<256 && same(epoch);i++){
        snprintf(dest,20,"1:/IC%04X%02X.%s",(unsigned)epoch&65535u,i,kind=='T'?"TMP":"BAK");
        int state=file_state(dest);
        if(!state)return true;
        if(state<0)return false;
    }
    return false;
}
#include "control_spool.inc"
static bool verify(const char *path,const uint8_t *src,unsigned n,uint32_t epoch)
{
    FIL f;
    if(!same(epoch) || f_open(&f,path,FA_READ)!=FR_OK)return false;
    bool ok=f_size(&f)==n;
    uint8_t block[256];
    for(unsigned pos=0;ok && pos<n;){
        UINT count=0,want=n-pos>sizeof block?sizeof block:n-pos;
        ok=same(epoch) && f_read(&f,block,want,&count)==FR_OK && count==want &&
           !memcmp(src+pos,block,want);
        pos+=want;
    }
    return f_close(&f)==FR_OK && ok && same(epoch);
}
static bool commit(const char *name,const uint8_t *src,unsigned n,uint32_t epoch)
{
    char dest[20],tmp[20],backup[20];
    if(!name || !*name || strlen(name)>12 || strpbrk(name,":/\\") || !same(epoch))return false;
    snprintf(dest,sizeof dest,"1:/%s",name);
    int had=file_state(dest);
    if(had<0 || (had && !available(backup,'B',epoch)))return false;
    /* User-confirmed removal is a rename. Re-import the .BAK from a card
     * reader if it was accidental. Existing backups are never reused. */
    if(!src)return had && same(epoch) && f_rename(dest,backup)==FR_OK && card_sync();
    if(had && verify(dest,src,n,epoch))return true;
    if(!available(tmp,'T',epoch))return false;
    FIL f;
    if(!same(epoch) || f_open(&f,tmp,FA_CREATE_NEW|FA_WRITE)!=FR_OK)return false;
    bool ok=true;
    for(unsigned pos=0;ok && pos<n;){
        UINT want=n-pos>256u?256u:n-pos,written=0;
        ok=same(epoch) && f_write(&f,src+pos,want,&written)==FR_OK && written==want;
        pos+=want;
    }
    if(ok)ok=same(epoch) && f_sync(&f)==FR_OK;
    ok=f_close(&f)==FR_OK && ok && same(epoch) && card_sync() && verify(tmp,src,n,epoch);
    bool moved=false;
    if(ok && had)ok=moved=same(epoch) && f_rename(dest,backup)==FR_OK;
    if(ok && same(epoch) && f_rename(tmp,dest)==FR_OK){
        if(same(epoch) && card_sync() && verify(dest,src,n,epoch))return true;
        if(same(epoch) && f_rename(dest,tmp)!=FR_OK)return false;
    }
    if(moved && same(epoch))f_rename(backup,dest);
    if(same(epoch))f_unlink(tmp);
    return false;
}
bool control_card_write(const char *name,const uint8_t *bytes,unsigned n,uint32_t epoch)
{
    static FATFS fs;
    if(!same(epoch) || !card_start())return false;
    bool ok=f_mount(&fs,"1:",1)==FR_OK && commit(name,bytes,n,epoch);
    FRESULT close=f_mount(NULL,"1:",0);
    card_stop();
    return ok && close==FR_OK && same(epoch);
}
