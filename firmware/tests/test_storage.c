#include "board_io.h"
#include "ff.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t data[BADGE_FB_SIZE+12];
static size_t size;
static bool present=true, mounted, powered, short_write, pull_on_write, fail_sync, fail_mount;
FSIZE_t mock_size(void) { return size; }
bool card_present(void) { return present; }
bool card_start(void) { return powered=present; }
void card_stop(void) { assert(!mounted); powered=false; }
bool card_sync(void) { return present && !fail_sync; }
FRESULT f_mount(FATFS *fs,const char *path,int now)
{ (void)path; (void)now; assert(powered); mounted=fs!=NULL; return fs && fail_mount ? FR_NOT_READY : FR_OK; }
FRESULT f_open(FIL *f,const char *path,int mode)
{ (void)path;(void)mode; assert(mounted); f->pos=0;return FR_OK; }
FRESULT f_close(FIL *f) { (void)f;return present?FR_OK:FR_DISK_ERR; }
FRESULT f_lseek(FIL *f,FSIZE_t to) { assert(to<=size);f->pos=to;return FR_OK; }
FRESULT f_truncate(FIL *f) {size=f->pos;return FR_OK;}
FRESULT f_read(FIL *f,void *dst,UINT n,UINT *read)
{assert(f->pos+n<=size);memcpy(dst,data+f->pos,n);f->pos+=n;*read=n;return FR_OK;}
FRESULT f_write(FIL *f,const void *src,UINT n,UINT *written)
{
    if (short_write || pull_on_write) n=2;
    assert(f->pos+n<=sizeof(data));
    memcpy(data+f->pos,src,n);f->pos+=n;size=f->pos;*written=n;
    if (pull_on_write) present=false;
    return present?FR_OK:FR_DISK_ERR;
}
FRESULT f_sync(FIL *f) {(void)f;return fail_sync?FR_DISK_ERR:FR_OK;}
int main(void)
{
    assert(storage_append("1,2\r\n")==0 && !powered && size==5);
    short_write=true; assert(storage_append("3,4\r\n")!=0 && !powered);
    short_write=false; assert(storage_append("5,6\r\n")==0 && size==10);
    assert(!memcmp(data,"1,2\r\n5,6\r\n",size));
    pull_on_write=true; assert(storage_append("7,8\r\n")!=0 && !powered);
    assert(storage_append("9\r\n")==-1);
    present=true;pull_on_write=false;assert(storage_append("9\r\n")==0 && size==13);
    fail_mount=true;assert(storage_append("0\r\n")!=0 && !mounted && !powered);fail_mount=false;
    fail_sync=true;assert(storage_append("0\r\n")!=0 && !mounted && !powered);fail_sync=false;
    memcpy(data,"user text",9);size=9;assert(storage_append("0\r\n")!=0 && size==9);
    assert(storage_air2("9,5,2\r\n")!=0 && size==9);
    memcpy(data,"1,2\r\n3,-2",9);size=9;
    assert(storage_air2("7,8\r\n")==0 && size==10);
    assert(!memcmp(data,"1,2\r\n7,8\r\n",size));
    static uint8_t img[BADGE_FB_SIZE];
    size=sizeof(data);memset(data,0,size);memcpy(data,"BKG1\xE0\x01\x20\x03",8);
    uint32_t check=badge_crc32(data+12,BADGE_FB_SIZE);
    for(int i=0;i<4;++i)data[8+i]=(uint8_t)(check>>(8*i));
    assert(storage_image(img));data[100]^=1;assert(!storage_image(img) && !powered);
    puts("PASS storage: append, full/short write, pull/reinsert, partial-record repair, mount/sync errors, foreign tail, valid/corrupt image and rail cleanup");
}
