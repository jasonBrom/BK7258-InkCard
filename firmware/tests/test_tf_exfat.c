/* This translation unit is for the host only. Emulate the first 16 MiB
 * of a blank SDXC in RAM. No device path and no SDK disk driver. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "ff.h"
#include "diskio.h"
#include "board_io.h"
enum { SIZE=512u, TOTAL=125829120u, VISIBLE=32768u };
static uint8_t memory[VISIBLE][SIZE];
static unsigned reads,writes,stops;
static bool inserted=true,ready;
static int lock;
DSTATUS disk_initialize(BYTE d){return d==1?0:STA_NOINIT;}
DSTATUS disk_status(BYTE d){return disk_initialize(d);}
DSTATUS disk_uninitialize(BYTE d){return disk_initialize(d);}
DRESULT disk_ioctl(BYTE d,BYTE cmd,void *dest)
{
    assert(d==1);
    if(cmd==GET_SECTOR_SIZE){*(WORD*)dest=SIZE;return RES_OK;}
    if(cmd==GET_SECTOR_COUNT){*(DWORD*)dest=TOTAL;return RES_OK;}
    if(cmd==GET_BLOCK_SIZE){*(DWORD*)dest=128;return RES_OK;}
    return cmd==CTRL_SYNC?RES_OK:RES_PARERR;
}
DRESULT disk_read(BYTE d,BYTE *dest,DWORD sector,UINT n)
{
    assert(d==1 && n && sector<VISIBLE && n<=VISIBLE-sector);
    reads++;memcpy(dest,(uint8_t*)memory+sector*SIZE,n*SIZE);return RES_OK;
}
DRESULT disk_write(BYTE d,BYTE *src,DWORD sector,UINT n)
{
    assert(d==1 && n && sector<VISIBLE && n<=VISIBLE-sector);
    writes++;memcpy((uint8_t*)memory+sector*SIZE,src,n*SIZE);return RES_OK;
}
void *ff_memalloc(UINT n){return malloc(n);}
void ff_memfree(void *ptr){free(ptr);}
int ff_cre_syncobj(BYTE vol,FF_SYNC_t *out){*out=&lock;return vol==1;}
int ff_req_grant(FF_SYNC_t obj){return obj==&lock;}
void ff_rel_grant(FF_SYNC_t obj){assert(obj==&lock);}
int ff_del_syncobj(FF_SYNC_t obj){return obj==&lock;}
bool card_present(void){return inserted;}
bool card_start(void){return ready;}
bool card_sync(void){return ready;}
void card_stop(void){stops++;}

int main(void)
{
    static BYTE scratch[16384];
    static FATFS fs;
    FIL fp;UINT n;char text[64]={0};
    inserted=false;
    assert(storage_air2("1,2\n")==-1);
    inserted=true;
    assert(storage_air2("1,2\n")==FR_NOT_READY && !reads && !writes && !stops);
    ready=true;
    assert(storage_air2("1,2\n")==FR_NO_FILESYSTEM && reads && !writes && stops==1);
    /* Only our private memory array can be written by this FatFs instance. */
    assert(f_mkfs("1:",FM_EXFAT,128u*1024u,scratch,sizeof scratch)==FR_OK);
    assert(storage_air2("1,2,3\r\n")==FR_OK);
    assert(storage_air2("4,5,6\r\n")==FR_OK && stops==3);
    unsigned committed=writes;
    ready=false;
    assert(storage_air2("7,8,9\r\n")==FR_NOT_READY && writes==committed);
    ready=true;
    assert(f_mount(&fs,"1:",1)==FR_OK && fs.fs_type==FS_EXFAT && fs.csize==256);
    assert(f_open(&fp,"1:/AIR2.CSV",FA_READ)==FR_OK);
    assert(f_read(&fp,text,sizeof text,&n)==FR_OK && n==14 && !memcmp(text,"1,2,3\r\n4,5,6\r\n",14));
    assert(f_close(&fp)==FR_OK && f_mount(NULL,"1:",0)==FR_OK && writes==committed);
    puts("PASS RAM-only SDK exFAT: missing card, timeout before mount, blank media, 128 KiB clusters, two appends and remount");
    return 0;
}
