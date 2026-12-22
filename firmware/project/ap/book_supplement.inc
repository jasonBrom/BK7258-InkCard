/* Optional per-book images for supplementary-plane ideographs in MiSans L3.
 * No font interpreter or storage I/O in the paint path. Imported images
 * are used only in the matching external book and never for system labels,
 * dialogs, URLs, pairing screens or ordinary MiSans characters. */
enum { EXTRA_CAP=1024, EXTRA_PREFIX=20, EXTRA_ENTRY=80, EXTRA_EMPTY=24 };
static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static bool book_tile_valid(const uint8_t *p)
{
    if(badge_crc32(p,76)!=read_le32(p+76))return false;
    p+=4;
    if(p[0] || p[1] || p[2] || p[69] || p[70] || p[71])return false;
    uint8_t used=0;
    for(unsigned j=3;j<69;j+=3){
        if((p[j]&128) || (p[j+2]&1))return false;
        used|=p[j]|p[j+1]|p[j+2];
    }
    return used!=0;
}
static bool extra_valid(const uint8_t *file,unsigned n,unsigned count)
{
    if(memcmp(file,"INKMI3\r\n",8) || read_le32(file+8)!=reader.pos.size ||
       read_le32(file+12)!=reader.pos.fingerprint || read_le32(file+16)!=count ||
       read_le32(file+n-4)!=badge_crc32(file,n-4))return false;
    uint32_t prior=0x1ffff;
    for(unsigned i=0;i<count;i++){
        const uint8_t *p=file+EXTRA_PREFIX+EXTRA_ENTRY*i;
        uint32_t cp=read_le32(p);
        if(cp<=prior || cp>0x323af || !book_tile_valid(p))return false;
        prior=cp;
    }
    return true;
}
static void load_extra(void)
{
    int length=storage_size("BOOK.MI3");
    if(length<EXTRA_EMPTY+EXTRA_ENTRY || length>EXTRA_EMPTY+EXTRA_CAP*EXTRA_ENTRY ||
       (length-EXTRA_EMPTY)%EXTRA_ENTRY)return;
    unsigned n=(unsigned)length,count=(n-EXTRA_EMPTY)/EXTRA_ENTRY;
    uint8_t *file=psram_malloc(n);
    if(!file)return;
    if(storage_read("BOOK.MI3",file,n) && extra_valid(file,n,count)){
        reader.extra=file;reader.extra_count=count;
    }else psram_free(file);
}
unsigned book_extra_count(void){return reader.extra_count;}
const uint8_t *book_extra_tile(unsigned cp)
{
    if(!reader.extra || cp<0x20000 || cp>0x323af)return NULL;
    unsigned lo=0,hi=reader.extra_count;
    while(lo<hi){
        unsigned m=(lo+hi)/2;
        const uint8_t *p=reader.extra+EXTRA_PREFIX+EXTRA_ENTRY*m;
        uint32_t code=read_le32(p);
        if(code==cp)return book_tile_valid(p)?p+4:NULL;
        if(code<cp)lo=m+1;
        else hi=m;
    }
    return NULL;
}
