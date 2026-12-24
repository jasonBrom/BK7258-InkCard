/* Separate from the fixed-path management API. No directory name, archive
 * member or filename supplied by a remote peer is used as a path here. */
#include "book_storage.h"
#include "photo_files.h"
#include "reader/internal.h"
#include "storage.h"
#include "ff.h"
#include <stdio.h>

FRESULT ink_readdir(DIR *dir,FILINFO *info,WCHAR *name);

static bool as_utf8(const WCHAR *wide,char *dst)
{
    unsigned used=0;
    for(unsigned j=0;wide[j];j++){
        unsigned c=wide[j];
        if(c>=0xd800 && c<=0xdbff){
            unsigned second=wide[++j];
            if(second<0xdc00 || second>0xdfff)return false;
            c=0x10000+((c-0xd800)<<10)+second-0xdc00;
        }
        if(c<32 || c==127)return false;
        unsigned n=encode_utf8((byte *)dst+used,c);
        if(!n)return false;
        used+=n;
    }
    dst[used]=0;
    return used!=0;
}
static bool eq(const char *a,const char *b)
{
    while(*a && fold((byte)*a)==fold((byte)*b)){a++;b++;}
    return !*a && !*b;
}
static bool root_text(const char *alias)
{
    return eq(alias,"BOOK.TXT") || eq(alias,"NFC.TXT");
}
static bool insert(book_item_t *list,unsigned *count,unsigned limit,const FILINFO *f,
                   const char *name,const char *prefix)
{
    const char *alias=*f->altname?f->altname:f->fname;
    /* The fixed management slots use ASCII long extensions. Keep their
     * canonical names so the remote slot and the selected book agree. */
    if(strlen(name)<=12 && !strcmp(name,f->fname) && !strpbrk(name,":/\\"))alias=name;
    if(!*prefix && *count && eq(alias,"BOOK.TXT") && eq(list[0].path,"BOOK.TXT")){
        /* UTF-16, GBK and larger text files can use the normal decoder if
         * the classic UTF-8 reader cannot open the root BOOK.TXT. */
        list[0].size=f->fsize>DOC_MAX_SOURCE?DOC_MAX_SOURCE+1u:(unsigned)f->fsize;
        list[0].modified=((uint32_t)f->fdate<<16)|f->ftime;
    }
    if(!alias[0] || strlen(alias)>12 || strpbrk(alias,":/\\") ||
       !name[0] || name[0]=='.' || (!*prefix && root_text(alias)))return true;
    doc_kind_t kind=doc_format(name);
    if(!kind)return true;
    if(*count>=limit)return false;
    book_item_t *item=list+(*count)++;
    memset(item,0,sizeof *item);
    strcpy(item->path,prefix);
    strcat(item->path,alias);
    item->size=f->fsize>DOC_MAX_SOURCE?DOC_MAX_SOURCE+1u:(unsigned)f->fsize;
    item->modified=((uint32_t)f->fdate<<16)|f->ftime;
    item->kind=kind;
    unsigned n=(unsigned)(strrchr(name,'.')-name);
    if(!valid_utf8((const byte*)name,n)){
        name=alias;
        n=(unsigned)strlen(alias);
    }
    if(n>BOOK_ITEM_TITLE){
        n=BOOK_ITEM_TITLE;
        while(n && (name[n]&0xc0)==0x80)n--;
    }
    for(unsigned i=0;i<n;i++)item->title[i]=(byte)name[i]<32?' ':name[i];
    if(!valid_utf8((const byte*)item->title,n))snprintf(item->title,sizeof item->title,"TF %u",*count);
    return true;
}

static bool collect(const char *dir,const char *prefix,book_item_t *list,unsigned *count,unsigned limit)
{
    DIR directory;
    FRESULT r=f_opendir(&directory,dir);
    if(r==FR_NO_PATH || r==FR_NO_FILE)return true;
    if(r!=FR_OK)return false;
    FILINFO info;
    WCHAR wide[FF_MAX_LFN+1];
    char utf8[FF_MAX_LFN*3+1];
    bool ok=false;
    for(unsigned i=0;i<8192 && storage_ready();i++){
        if(ink_readdir(&directory,&info,wide)!=FR_OK)break;
        if(!info.fname[0]){ok=true;break;}
        if(info.fattrib&(AM_DIR|AM_HID|AM_SYS))continue;
        const char *name=as_utf8(wide,utf8)?utf8:info.fname;
        if(!insert(list,count,limit,&info,name,prefix))break;
    }
    return f_closedir(&directory)==FR_OK && ok;
}

bool storage_books(book_item_t *list,unsigned *count,unsigned limit)
{
    if(!storage_ready())return false;
    bool root=collect("1:/","",list,count,limit);
    bool sub=collect("1:/BOOKS","BOOKS/",list,count,limit);
    return root && sub && storage_ready();
}
static bool matches(const book_item_t *item,const char *path)
{
    FILINFO info;
    return storage_ready() && f_stat(path,&info)==FR_OK && !(info.fattrib&AM_DIR) &&
           info.fsize==item->size && (((uint32_t)info.fdate<<16)|info.ftime)==item->modified;
}
bool storage_same_book(const book_item_t *item)
{
    char path[24];
    snprintf(path,sizeof path,"1:/%s",item->path);
    return matches(item,path);
}

static bool part(void *context,uint32_t offset,void *dst,unsigned length)
{
    FIL *file=context;
    if(!storage_ready() || (f_tell(file)!=offset && f_lseek(file,offset)!=FR_OK) ||
       f_tell(file)!=offset)return false;
    for(unsigned pos=0;pos<length;){
        UINT want=length-pos>16384?16384:length-pos,got=0;
        if(f_read(file,(byte*)dst+pos,want,&got)!=FR_OK || got!=want || !storage_ready())return false;
        pos+=got;
    }
    return true;
}
#include "originals.inc"

static doc_result_t load_book(const book_item_t *item,document_t *out,bool preview,doc_window_t *window,doc_stop_t *stop)
{
    if(item->size>DOC_MAX_SOURCE)return DOC_LIMIT;
    char path[24];
    snprintf(path,sizeof path,"1:/%s",item->path);
    if(!matches(item,path))return DOC_IO;
    FIL *fp=doc_malloc(sizeof *fp);
    if(!fp)return DOC_NOMEM;
    doc_result_t result=DOC_IO;
    if(f_open(fp,path,FA_READ)==FR_OK){
        doc_source_t src={fp,item->size,part};
        if(f_size(fp)==item->size)result=preview?doc_preview_until(&src,item->kind,out,stop):doc_window(&src,item->kind,window,out);
        if(f_close(fp)!=FR_OK || !storage_ready()){
            if(!result)doc_release(out);
            result=DOC_IO;
        }
    }
    doc_free(fp);
    return result;
}
doc_result_t storage_preview(const book_item_t *item,document_t *out)
{
    return storage_preview_until(item,out,NULL);
}
doc_result_t storage_preview_until(const book_item_t *item,document_t *out,doc_stop_t *stop)
{
    return load_book(item,out,true,NULL,stop);
}
doc_result_t storage_document(const book_item_t *item,document_t *out)
{
    return load_book(item,out,false,NULL,NULL);
}
doc_result_t storage_window(const book_item_t *item,doc_window_t *window,document_t *out)
{
    return load_book(item,out,false,window,NULL);
}
