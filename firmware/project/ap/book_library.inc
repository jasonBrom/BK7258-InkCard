/* Directory entries survive page changes. The open volume has a separate
 * identity so that a card swap cannot redirect a deferred position write. */
static book_item_t *library;
static unsigned listed,choice,revision;
unsigned book_revision(void){return revision;}
static bool incomplete;
unsigned book_count(void){return listed;}
bool book_list_cut(void){return incomplete;}
unsigned book_choice(void){return choice;}
const char *book_list_title(unsigned i){return i<listed?library[i].title:"";}
const char *book_list_kind(unsigned i){return i<listed?doc_label(library[i].kind):"TXT";}
const char *book_list_path(unsigned i){return i<listed?library[i].path:"";}
unsigned book_list_bytes(unsigned i){return i<listed?library[i].size:0;}
static bool legacy_item(unsigned i){return i>=listed || !strcmp(library[i].path,"BOOK.TXT");}

#include "book_jackets.inc"

static void select_front(unsigned i)
{
    if(choice<listed && legacy_item(choice) && !legacy_item(i) && front.custom){
        clear_legacy();
        legacy_jacket=front;
        legacy_bytes=card_alloc;
        card_alloc=NULL;
    }
    front_loaded=false;
    choice=i<listed?i:0;
    if(legacy_item(choice)){
        clear_legacy();
        uint8_t head[BOOK_FRONT];
        int size=storage_head("BOOK.TXT",head,sizeof head);
        book_catalog(head,size);
        if(choice<listed && *front.title)strcpy(library[choice].title,front.title);
    }else{
        card_clear_art();
        memset(&front,0,sizeof front);
        book_item_t *item=library+choice;
        front.bytes=item->size;
        front.invalid=!item->size || item->size>DOC_MAX_SOURCE;
        strcpy(card_fallback,item->title);
        strcpy(front.title,card_fallback);
    }
}
void book_scan(void)
{
    clear_jackets();
    char last[20]={0};
    if(choice<listed)strcpy(last,library[choice].path);
    if(!++revision)revision=1;
    listed=choice=0;
    if(!library)library=psram_malloc(BOOK_COUNT_LIMIT*sizeof *library);
    storage_read_begin();
    select_front(0);
    if(library){
        if(front.bytes || front.invalid){
            library[0]=(book_item_t){.size=front.bytes,.kind=DOC_TXT,.path="BOOK.TXT"};
            strcpy(library[0].title,*front.title?front.title:"BOOK.TXT");
            listed=1;
        }
        incomplete=!storage_books(library,&listed,BOOK_COUNT_LIMIT);
        /* Keep BOOK.TXT first. Sort the remaining display names without
         * recursively opening every archive on insertion or at boot. */
        unsigned first=listed && legacy_item(0)?1:0;
        for(unsigned i=first+1;i<listed;i++){
            book_item_t entry=library[i];
            unsigned j=i;
            while(j>first && strcmp(library[j-1].title,entry.title)>0){
                library[j]=library[j-1];j--;
            }
            library[j]=entry;
        }
        for(unsigned i=0;i<listed;i++)if(!strcmp(last,library[i].path)){choice=i;break;}
        if(!legacy_item(choice))select_front(choice);
    }else incomplete=true;
    storage_read_end();
}

static const char *prepare_text(char *allocation,unsigned bytes);
static const char *load_document(void)
{
    document_t d={0};
    doc_result_t result;
    do {
        result=storage_window(&reader.item,&reader.window,&d);
        if(result!=DOC_EMPTY || reader.window.index+1>=reader.window.count)break;
        ++reader.window.index;
    }while(true);
    if(result!=DOC_OK)return doc_message(result);
    const char *error=prepare_text((char*)d.text,d.length);
    d.text=NULL; /* prepare_text consumes the allocation, including on error. */
    if(!error){
        reader.links=d.links;d.links=NULL;
        reader.link_count=d.link_count;reader.link_cut=d.link_cut;
        card_clear_art();
        if(*d.title){
            strcpy(front.title,d.title);
            strcpy(library[choice].title,d.title);
        }
        strcpy(front.author,d.author);
        front.custom=*d.title || *d.author || d.cover;
        front.width=d.width;front.height=d.height;
        front.pixels=card_alloc=d.cover;front.tone=d.cover_tone;
        d.cover=NULL;
        front.invalid=false;
        front_loaded=true;
    }
    doc_release(&d);
    return error;
}
static void bookmark_paths(void)
{
    if(!reader.original)return;
    uint32_t id=badge_crc32(reader.item.path,(unsigned)strlen(reader.item.path))^reader.pos.fingerprint;
    for(unsigned i=0;i<2;i++)
        snprintf(reader.paths[i],sizeof reader.paths[i],"%08lX.IB%u",(unsigned long)id,i);
}
static const char *bookmark_path(unsigned i)
{
    return reader.original?reader.paths[i]:slots[i];
}
static bool same_volume(void)
{
    return reader.original?storage_same_book(&reader.item):storage_size("BOOK.TXT")==reader.source_size;
}
bool book_show_front(unsigned index)
{
    if(index>=listed || shelf_epoch!=card_change_count())return false;
    book_close();
    storage_read_begin();
    select_front(index);
    storage_read_end();
    return shelf_epoch==card_change_count();
}
bool book_select(unsigned index)
{
    if(!book_show_front(index))return false;
    book_open();
    return book_total()!=0;
}
