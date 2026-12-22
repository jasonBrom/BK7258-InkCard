/* Foreground task only. Keep the previous valid file through staging,
 * sync, promotion and readback. Only our own newly created staging file may
 * be removed. Named backups are never overwritten or unlinked. */
#include "storage.h"
#include "inference.h"
#include "air_usb.h"
#include "ff.h"
#include <stdio.h>
#include <string.h>

#define SLOT "1:/GASMODEL.BIN"
#define PREV "1:/GASMODEL.OLD"
static bool slot_check(unsigned stage,FRESULT r)
{
    air_usb_slot_note(stage,(unsigned)r);
    return r==FR_OK;
}
static bool same_card(uint32_t epoch)
{
    return card_present() && card_change_count()==epoch && !board_level(PIN_USB_PRESENT_N);
}
static bool identical(const char *path,const uint8_t *src,unsigned n,uint32_t epoch)
{
    FIL f;
    if(!same_card(epoch) || f_open(&f,path,FA_READ)!=FR_OK)return false;
    bool ok=f_size(&f)==n;
    uint8_t block[128];
    for(unsigned i=0;ok && i<n;i+=sizeof block){
        unsigned want=n-i<sizeof block?n-i:sizeof block;
        UINT done=0;
        ok=same_card(epoch) && f_read(&f,block,want,&done)==FR_OK && done==want &&
            !memcmp(block,src+i,want);
    }
    return f_close(&f)==FR_OK && ok && same_card(epoch);
}
static int state_of(const char *name)
{
    FILINFO info;
    FRESULT f=f_stat(name,&info);
    if(f==FR_NO_FILE)return 0;
    if(f!=FR_OK || (info.fattrib&(AM_DIR|AM_RDO)) || !info.fsize || info.fsize>AI_OFFSET+AI_LIMIT+4u)return -1;
    return 1;
}
static bool name_for(char dest[20],uint32_t id,bool backup)
{
    FILINFO i;
    for(unsigned k=0;k<128;k++){
        snprintf(dest,20,"1:/%c%07lX.%s",backup?'B':'T',(unsigned long)((id+k)&0x0fffffffu),backup?"BAK":"TMP");
        FRESULT r=f_stat(dest,&i);
        if(r==FR_NO_FILE)return true;
        if(r!=FR_OK)return false;
    }
    return false;
}
/* A valid-looking zero in FAT32 FSInfo can prevent create_chain() from
 * looking at the allocation table. Invalidate the *in-memory* counter only.
 * This SDK's f_getfree then walks the FAT or exFAT bitmap. Never assume
 * that a missing or stale value means any particular cluster is free. */
static bool capacity(FATFS *fs,unsigned n,uint32_t epoch)
{
    if(!same_card(epoch) || fs->n_fatent<=2 || !fs->csize)return false;
#if FF_MIN_SS == FF_MAX_SS
    uint32_t sector=FF_MIN_SS;
#else
    uint32_t sector=fs->ssize;
#endif
    if(sector<512 || sector>4096 || (sector&(sector-1u)))return false;
    uint32_t unit=sector*(uint32_t)fs->csize,required=(n+unit-1)/unit;
    uint32_t total=fs->n_fatent-2,cached=fs->free_clst;
    unsigned quality=1;
    if(cached<required || cached>total){
        quality=cached>total?2:3;
        fs->free_clst=0xffffffffu;
    }
    air_usb_slot_note(17,0);
    FATFS *disk=NULL;DWORD count=0;
    FRESULT ret=f_getfree("1:",&count,&disk);
    if(ret!=FR_OK || fs!=disk || count>total || !same_card(epoch)){
        air_usb_slot_space(fs->fs_type,4,cached,0,total,unit);
        air_usb_slot_note(17,ret!=FR_OK?(unsigned)ret:254u);
        return false;
    }
    air_usb_slot_space(fs->fs_type,quality,cached,count,total,unit);
    if(count<required){air_usb_slot_note(18,0);return false;}
    return true;
}
static bool install(FATFS *fs,const uint8_t *src,unsigned n,uint32_t id,uint32_t epoch)
{
    char tmp[20],backup[20];
    air_usb_slot_note(3,0);
    int active=state_of(SLOT),old=state_of(PREV);
    if(active<0 || old<0 || !same_card(epoch))return false;
    if(active && identical(SLOT,src,n,epoch))return true;
    if(!capacity(fs,n,epoch))return false;
    air_usb_slot_note(4,0);
    if(!name_for(tmp,id,false) || (active && old && !name_for(backup,id,true)))return false;
    FIL f;
    if(!same_card(epoch) || !slot_check(5,f_open(&f,tmp,FA_CREATE_NEW|FA_WRITE)))return false;
    /* Sub-sector requests keep the model off the direct multi-block path. */
    bool ok=true;
    for(unsigned i=0;ok && i<n;i+=256u){
        UINT want=n-i>256u?256u:n-i,written=0;
        ok=same_card(epoch) && slot_check(6,f_write(&f,src+i,want,&written));
        air_usb_slot_bytes(i+written);
        if(ok && written!=want){air_usb_slot_note(6,255);ok=false;}
    }
    if(ok && same_card(epoch))ok=slot_check(7,f_sync(&f));
    else ok=false;
    FRESULT closed=f_close(&f);
    if(ok)ok=slot_check(8,closed);
    if(ok){air_usb_slot_note(9,0);ok=same_card(epoch) && card_sync();}
    bool moved=false,staged=true;
    if(!ok)goto rollback;
    air_usb_slot_note(10,0);
    if(!identical(tmp,src,n,epoch))goto rollback;
    if(active){
        if(old && (!same_card(epoch) || !slot_check(11,f_rename(PREV,backup)) || !card_sync()))goto rollback;
        if(!same_card(epoch) || !slot_check(12,f_rename(SLOT,PREV)))goto rollback;
        moved=true;
        if(!card_sync())goto rollback;
    }
    /* If power fails here, load() checks PREV before the older BOSCH.BIN. */
    if(!same_card(epoch) || !slot_check(13,f_rename(tmp,SLOT)))goto rollback;
    staged=false;
    air_usb_slot_note(14,0);
    if(same_card(epoch) && card_sync() && identical(SLOT,src,n,epoch))return true;
    if(same_card(epoch) && f_rename(SLOT,tmp)==FR_OK)staged=true;
rollback:
    if(moved && staged && same_card(epoch)) (void)f_rename(PREV,SLOT);
    if(staged && same_card(epoch)) (void)f_unlink(tmp);
    if(same_card(epoch)) (void)card_sync();
    return false;
}
uint8_t storage_install_model(const uint8_t *src,unsigned size,uint32_t id,uint32_t epoch)
{
    uint32_t checked=0;
    if(!same_card(epoch))return 7;
    if(!inference_probe(src,size,&checked) || checked!=id)return 5;
    if(!same_card(epoch))return 7;
    air_usb_slot_note(1,0);
    if(!card_start())return 6;
    /* Foreground only. Keep this 4 KiB sector window off the task stack. */
    static FATFS fs;
    bool ok=slot_check(2,f_mount(&fs,"1:",1)) && install(&fs,src,size,id,epoch);
    FRESULT end=f_mount(NULL,"1:",0);
    if(ok)ok=slot_check(15,end);
    card_stop();
    if(!ok || !same_card(epoch))return 6;
    air_usb_slot_note(16,0);
    return 0;
}
