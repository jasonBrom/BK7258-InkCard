/* Host adapter for the SDK FatFs implementation. No drive is opened.
 * The only input is a generated sparse FAT32 fixture, mounted read-only. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "ff.h"
#include "diskio.h"
#include "book_storage.h"
#include "photo_files.h"
static uint32_t media_epoch;
uint32_t card_change_count(void){return media_epoch;}

static FILE *fixture;
static bool present=true;
bool storage_ready(void){return present;}
DSTATUS disk_initialize(BYTE d){return d==1?0:STA_NOINIT;}
DSTATUS disk_status(BYTE d){return disk_initialize(d);}
DSTATUS disk_uninitialize(BYTE d){return disk_initialize(d);}
DRESULT disk_ioctl(BYTE d,BYTE cmd,void *dest)
{
    assert(d==1);
    if(cmd==GET_SECTOR_SIZE){*(WORD*)dest=512;return RES_OK;}
    if(cmd==CTRL_SYNC)return RES_OK;
    return RES_PARERR;
}
DRESULT disk_read(BYTE d,BYTE *dest,DWORD sector,UINT n)
{
    assert(d==1 && sector<68632 && n<=68632-sector);
    return !fseek(fixture,sector*512L,SEEK_SET) && fread(dest,512,n,fixture)==n?RES_OK:RES_ERROR;
}
DRESULT disk_write(BYTE d,BYTE *src,DWORD sector,UINT n)
{
    (void)d;(void)src;(void)sector;(void)n;
    assert(!"No writes while enumerating and reading books");
    return RES_ERROR;
}
void *ff_memalloc(UINT n){return malloc(n);}
void ff_memfree(void *ptr){free(ptr);}
int ff_cre_syncobj(BYTE vol,FF_SYNC_t *out){*out=fixture;return vol==1;}
int ff_req_grant(FF_SYNC_t obj){return obj==fixture;}
void ff_rel_grant(FF_SYNC_t obj){assert(obj==fixture);}
int ff_del_syncobj(FF_SYNC_t obj){return obj==fixture;}
int main(void)
{
    static FATFS fs;
    fixture=fopen("books.img","rb");
    assert(fixture && f_mount(&fs,"1:",1)==FR_OK && fs.fs_type==FS_FAT32);
    book_item_t books[12]={0};
    unsigned count=0;
    assert(storage_books(books,&count,12));
    assert(count==4);
    const char *const names[]={"ICB00","山脊上的风","山间漫步·读卡器版本 01","山间漫步·读卡器版本 02"};
    const char *const paths[]={"ICB00.MD","RIDGE~1.TXT","BOOKS/WALK~1.EPU","BOOKS/WALK~2.AZW"};
    const char *const expect[]={"hill","山风","开始","山间清风"};
    for(unsigned i=0;i<count;i++){
        book_item_t *b=books+i;
        assert(!strcmp(b->title,names[i]) && !strcmp(b->path,paths[i]));
        assert(storage_same_book(b));
        document_t out={0};
        if(i>=2){
            assert(storage_preview(b,&out)==DOC_OK && !out.length && !out.text);
            if(i==2)assert(out.width==384 && out.height==288 && out.cover && *out.title && *out.author);
            doc_release(&out);
        }else assert(storage_preview(b,&out)==DOC_UNSUPPORTED && !out.text);
        assert(storage_document(b,&out)==DOC_OK && out.length);
        unsigned n=(unsigned)strlen(expect[i]);
        bool found=false;
        for(unsigned j=0;j+n<=out.length;j++)if(!memcmp(out.text+j,expect[i],n)){found=true;break;}
        assert(found);
        doc_release(&out);
        b->modified++;
        assert(!storage_same_book(b) && storage_document(b,&out)==DOC_IO);
        assert(storage_preview(b,&out)==DOC_IO && !out.text && !out.cover);
    }
    count=0;
    assert(!storage_books(books,&count,3) && count==3);
    uint8_t ids[3]={0};
    assert(originals_scan(ids,3)==1 && ids[0]==100 && !ids[1]);
    assert(!strcmp(original_name(100),"山野的风") && !original_name(101));
    photo_light_t image;
    assert(original_load(100,&image) && image.w==16 && image.h==12);
    for(unsigned i=0;i<16;i++)assert(image.pixels[i]==(i<8?0:255));
    original_release(&image);
    ++media_epoch;
    assert(!original_name(100) && !original_load(100,&image));
    assert(!originals_scan(ids,0));
    present=false;
    assert(!storage_same_book(books));
    assert(f_mount(NULL,"1:",0)==FR_OK);
    fclose(fixture);
    puts("PASS SDK FAT32: Chinese LFN, root & BOOKS, aliases, two near-identical filenames, GBK, EPUB, AZW3, hidden files, slot cap, card change");
    return 0;
}
