/* One visible shelf in PSRAM. Each pass inspects at most one archive
 * and the caller services keys and air sampling between passes. Nothing
 * here can open a book, change its position or create files on the card. */
enum { JACKET_SLOTS=6 };
typedef struct {
    unsigned serial;
    book_card_t book;
} jacket_t;
static jacket_t *jackets;
static uint32_t shelf_epoch;
static bool shelf_dirty,front_loaded;
/* BOOK.ICV owns its header and bitmap in one allocation. It is not an
 * archive thumbnail and must remain visible beside a different volume. */
static book_card_t legacy_jacket;
static uint8_t *legacy_bytes;
static void clear_legacy(void)
{
    if(legacy_bytes)psram_free(legacy_bytes);
    legacy_bytes=NULL;
    memset(&legacy_jacket,0,sizeof legacy_jacket);
}
/* Progress is shown only after this card has actually paginated the
 * volume. A stale bookmark must never be guessed from the byte count. */
static struct {
    unsigned page,total,bytes;
    uint32_t epoch,modified;
    char path[20];
} last_volume;
static void remember_volume(void)
{
    if(!reader.total || reader.detached || reader.error || choice>=listed ||
       shelf_epoch!=reader.media_epoch || shelf_epoch!=card_change_count())return;
    const book_item_t *v=library+choice;
    if(reader.original && strcmp(v->path,reader.item.path))return;
    if(!reader.original && !legacy_item(choice))return;
    last_volume.page=reader.page+1;last_volume.total=reader.total;
    last_volume.epoch=reader.media_epoch;last_volume.modified=v->modified;
    last_volume.bytes=v->size;
    strcpy(last_volume.path,v->path);
}
unsigned book_recent_page(unsigned i,unsigned *total)
{
    if(total)*total=0;
    if(!last_volume.page || i>=listed || card_change_count()!=last_volume.epoch)return 0;
    const book_item_t *v=library+i;
    if(v->size!=last_volume.bytes || v->modified!=last_volume.modified ||
       strcmp(v->path,last_volume.path))return 0;
    if(total)*total=last_volume.total;
    return last_volume.page;
}

static void free_jacket(jacket_t *j)
{
    if(j->book.pixels)psram_free((void *)j->book.pixels);
    memset(j,0,sizeof *j);
}
static void clear_jackets(void)
{
    clear_legacy();
    if(jackets){
        for(unsigned i=0;i<JACKET_SLOTS;i++)free_jacket(jackets+i);
        psram_free(jackets);
        jackets=NULL;
    }
    shelf_dirty=front_loaded=false;
    shelf_epoch=card_change_count();
}
static bool can_preview(unsigned i)
{
    if(i>=listed || legacy_item(i) || (i==choice && front_loaded))return false;
    const book_item_t *f=library+i;
    if(!f->size || f->size>DOC_MAX_SOURCE)return false;
    return f->kind>=DOC_DOCX && f->kind<=DOC_AZW3;
}
const book_card_t *book_jacket(unsigned i)
{
    if(i>=listed || shelf_epoch!=card_change_count())return NULL;
    if(i!=choice && legacy_item(i) && legacy_jacket.custom)return &legacy_jacket;
    if(can_preview(i) && jackets){
        const jacket_t *j=jackets+i%JACKET_SLOTS;
        if(j->serial==i+1)return &j->book;
    }
    return i==choice?&front:NULL;
}
static unsigned next_jacket(unsigned focus,unsigned rows)
{
    unsigned start=focus/rows*rows;
    for(unsigned k=0;k<rows;k++){
        unsigned i=start+(focus-start+k)%rows;
        if(can_preview(i) && (!jackets || jackets[i%JACKET_SLOTS].serial!=i+1))return i;
    }
    return listed;
}
bool book_jacket_pending(unsigned focus,unsigned rows)
{
    return rows && rows<=JACKET_SLOTS && focus<listed && shelf_epoch==card_change_count() &&
        (shelf_dirty || next_jacket(focus,rows)<listed);
}
unsigned book_jacket_step(unsigned focus,unsigned rows)
{
    /* Management requests already have a synchronous response contract. */
    return book_jacket_try(focus,rows,NULL,NULL);
}
static unsigned jacket_pass(unsigned focus,unsigned rows,bool (*stop)(void *),void *ctx,bool prime)
{
    if(!rows || rows>JACKET_SLOTS || focus>=listed || shelf_epoch!=card_change_count())return 0;
    unsigned i=next_jacket(focus,rows);
    unsigned flags=0;
    if(i<listed){
        if(!jackets){
            jackets=psram_malloc(sizeof *jackets*JACKET_SLOTS);
            if(!jackets)return 0;
            memset(jackets,0,sizeof *jackets*JACKET_SLOTS);
        }
        jacket_t *j=jackets+i%JACKET_SLOTS;
        const book_item_t *item=library+i;
        document_t d={0};
        doc_stop_t guard={.requested=stop,.ctx=ctx};
        if(doc_stopped(&guard))return BOOK_PREVIEW_YIELD|BOOK_PREVIEW_MORE;
        storage_read_begin();
        doc_result_t result=storage_preview_until(item,&d,stop?&guard:NULL);
        storage_read_end();
        if(shelf_epoch!=card_change_count()){
            doc_release(&d);
            clear_jackets();
            /* Do not process stale directory entries after a swap. */
            listed=choice=0;
            return 0;
        }
        /* Abandon only this pass. A cancelled read is not a missing
         * cover and cannot evict a different title in the same slot. */
        if(guard.stopped || (prime && result!=DOC_OK)){
            doc_release(&d);
            return BOOK_PREVIEW_READ|BOOK_PREVIEW_YIELD|BOOK_PREVIEW_MORE;
        }
        free_jacket(j);
        j->serial=i+1;
        book_card_t *b=&j->book;
        b->bytes=item->size;
        strcpy(b->title,*d.title && result==DOC_OK?d.title:item->title);
        if(result==DOC_OK){
            strcpy(b->author,d.author);
            b->pixels=d.cover;b->tone=d.cover_tone;
            b->width=d.width;b->height=d.height;
            d.cover=NULL;
            b->custom=*d.title || *d.author || b->pixels;
            if(b->custom && !prime)shelf_dirty=true;
        }
        doc_release(&d);
        flags=BOOK_PREVIEW_READ | (b->pixels?BOOK_PREVIEW_IMAGE:0u);
        if(next_jacket(focus,rows)<listed)return flags|BOOK_PREVIEW_MORE;
    }
    if(shelf_dirty && !prime){shelf_dirty=false;flags|=BOOK_PREVIEW_DRAW;}
    return flags;
}
unsigned book_jacket_try(unsigned focus,unsigned rows,bool (*stop)(void *),void *ctx)
{
    return jacket_pass(focus,rows,stop,ctx,false);
}
unsigned book_jacket_prime(bool (*stop)(void *),void *ctx)
{
    /* Hidden shelf. A miss or a transient TF error must not poison the
     * entry. Never evict an on-screen list or ask for an air-page paint. */
    if(shelf_dirty || !book_jacket_pending(choice,1))return 0;
    return jacket_pass(choice,1,stop,ctx,true);
}
