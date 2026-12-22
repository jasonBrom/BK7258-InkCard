/* Unmanaged photos are a separate, read-only catalogue. The card's short
 * name addresses the file. The Unicode name is only for the display. */
static book_item_t *originals;
static unsigned original_count;
static uint32_t original_epoch;

unsigned originals_scan(uint8_t *ids,unsigned capacity)
{
    if(originals)doc_free(originals);
    originals=NULL;original_count=0;
    original_epoch=card_change_count();
    if(!storage_ready() || !capacity || capacity>100)return 0;
    DIR folder;
    if(f_opendir(&folder,"1:/PHOTOS")!=FR_OK)return 0;
    FILINFO info;
    WCHAR wide[FF_MAX_LFN+1];
    char utf8[FF_MAX_LFN*3+1];
    for(unsigned k=0;k<4096 && original_count<capacity && storage_ready();k++){
        if(ink_readdir(&folder,&info,wide)!=FR_OK || !*info.fname)break;
        if((info.fattrib&(AM_DIR|AM_HID|AM_SYS)) || info.fsize<12 || info.fsize>PHOTO_JPEG_MAX)continue;
        const char *name=as_utf8(wide,utf8)?utf8:info.fname;
        const char *dot=strrchr(name,'.');
        if(!dot || *name=='.' || (!eq(dot,".jpg") && !eq(dot,".jpeg") && !eq(dot,".png")))continue;
        if(info.fsize>PHOTO_ORIGINAL_MAX && eq(dot,".png"))continue;
        const char *alias=*info.altname?info.altname:info.fname;
        if(!*alias || *alias=='.' || strlen(alias)>12 || strpbrk(alias,":/\\"))continue;
        if(!originals){
            originals=doc_malloc(capacity*sizeof *originals);
            if(!originals)break;
        }
        book_item_t item={.size=(unsigned)info.fsize,.modified=((uint32_t)info.fdate<<16)|info.ftime};
        strcpy(item.path,"PHOTOS/");strcat(item.path,alias);
        unsigned n=(unsigned)(dot-name);
        if(n>BOOK_ITEM_TITLE){
            n=BOOK_ITEM_TITLE;
            while(n && (name[n]&0xc0)==0x80)n--;
        }
        for(unsigned i=0;i<n;i++)item.title[i]=(byte)name[i]<32?' ':name[i];
        if(!n || !valid_utf8((const byte*)item.title,n))strcpy(item.title,alias);
        unsigned i=original_count++;
        while(i && strcmp(originals[i-1].title,item.title)>0){
            originals[i]=originals[i-1];--i;
        }
        originals[i]=item;
    }
    if(f_closedir(&folder)!=FR_OK || !storage_ready() || original_epoch!=card_change_count())original_count=0;
    for(unsigned i=0;i<original_count;i++)ids[i]=(uint8_t)(PHOTO_LOCAL+i);
    return original_count;
}
const char *original_name(unsigned id)
{
    unsigned i=id-PHOTO_LOCAL;
    return i<original_count && original_epoch==card_change_count()?originals[i].title:NULL;
}
bool original_load(unsigned id,photo_light_t *out)
{
    *out=(photo_light_t){0};
    if(!original_name(id))return false;
    const book_item_t *item=originals+(id-PHOTO_LOCAL);
    char path[24];
    snprintf(path,sizeof path,"1:/%s",item->path);
    if(!matches(item,path))return false;
    FIL *fp=doc_malloc(sizeof *fp);
    bool ok=false;
    if(fp && f_open(fp,path,FA_READ)==FR_OK){
        doc_source_t src={fp,item->size,part};
        ok=f_size(fp)==item->size && original_read(&src,out);
        if(f_close(fp)!=FR_OK || !storage_ready() || original_epoch!=card_change_count())ok=false;
    }
    if(fp)doc_free(fp);
    if(!ok)original_release(out);
    return ok;
}
