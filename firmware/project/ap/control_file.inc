/* Wire op 4/7 acquires one staging buffer in PSRAM. Type and numeric
 * slot, never the remote filename, choose the destination. File reads
 * and writes must start and finish on the same physical card. */
/* Each format gets eight add-only destinations. Directly copied books
 * outside this namespace stay under the owner's exclusive control. */
static const char *const book_ext[]={"EPUB","MOBI","AZW3","AZW","HTML","FB2","DOCX","MD","TXT","PDB"};
static bool book_type(unsigned type){return type>=ORIGINAL && type<ORIGINAL_END;}
static unsigned control_path(char name[16],unsigned type,unsigned slot)
{
    if(type==PHOTO && slot<100){
        if(slot)snprintf(name,16,"IMG%03u.BIN",slot);else strcpy(name,"BADGE.BIN");
        return PHOTO_PACKED;
    }
    if(type==GAME && slot<IGP_SLOTS){snprintf(name,16,"G%02u.IGP",slot);return IGP_BYTES;}
    if(book_type(type) && slot<8){
        snprintf(name,16,"ICB%02u.%s",slot,book_ext[type-ORIGINAL]);
        return DOC_MAX_SOURCE;
    }
    if(slot)return 0;
    switch(type){
    case PROJECTION:return PHOTO_PACKED;
    case TXT:strcpy(name,"BOOK.TXT");return MAX_BOOK;
    case COVER:strcpy(name,"BOOK.ICV");return COVER_LIMIT;
    case NFC_FILE:strcpy(name,"NFC.TXT");return TAG_URL_MAX;
    case MODEL:strcpy(name,"GASMODEL.BIN");return AI_OFFSET+AI_LIMIT+4;
    case AIR_LOG:strcpy(name,"AIR2.CSV");return MAX_LOG;
    case CLIMATE_LOG:strcpy(name,"BADGE.CSV");return MAX_LOG;
    default:return 0;
    }
}
static bool matching_name(const char *path,const char *name)
{
    while(*path && *name){
        char c=*path++;
        if(c>='a' && c<='z')c=(char)(c-32);
        if(c!=*name++)return false;
    }
    return !*path && !*name;
}
static unsigned managed_book(unsigned type,unsigned slot)
{
    char name[16];
    if(book_type(type) && control_path(name,type,slot))
        for(unsigned i=0;i<book_count();i++)if(matching_name(book_list_path(i),name))return i;
    return book_count();
}
static unsigned control_list(uint8_t *a)
{
    if(!card_present())return C_TF;
    uint32_t epoch=card_change_count();
    storage_read_begin();
    unsigned err=0;
    for(unsigned i=0;i<100;i++){
        char name[16];control_path(name,PHOTO,i);
        int n=storage_size(name);
        if(n==-2){err=C_IO;break;}
        if(n>0){a[16+i/8]|=1u<<(i%8);a[4]++;}
    }
    for(unsigned k=0;!err && k<IGP_SLOTS;k++){
        char name[16];control_path(name,GAME,k);
        int n=storage_size(name);
        if(n==-2){err=C_IO;break;}
        if(n>0){a[30+k/8]|=1u<<(k%8);a[5]++;}
    }
    for(unsigned k=TXT;!err && k<=CLIMATE_LOG;k++){
        if(k==GAME)continue;
        char name[16];control_path(name,k,0);
        int n=storage_size(name);
        if(n==-2){err=C_IO;break;}
        if(n>0)set32(a+32+k*4,n);
    }
    storage_read_end();
    if(!card_present() || epoch!=card_change_count())return C_CHANGED;
    /* Keep C_IO for old clients. Only LIST owns this reserved tail. */
    if(err==C_IO && card_no_reply()){a[88]='T';a[89]='F';a[90]=1;}
    set32(a+8,epoch);
    a[68]=1; /* Direct book transfer protocol revision. */
    for(unsigned type=ORIGINAL;type<ORIGINAL_END;type++)
        for(unsigned slot=0;slot<8;slot++)
            if(managed_book(type,slot)<book_count())a[69+type-ORIGINAL]|=(uint8_t)(1u<<slot);
    a[79]=(uint8_t)book_count();a[80]=book_list_cut();
    a[81]=1;a[82]=1;a[83]=1; /* shelf, jacket, optional packed pixels */
    set32(a+84,book_revision());
    return err;
}
/* Expose three display titles at a time, never arbitrary paths. These
 * cookies bind an index to the same card and scan the user just saw. */
static bool catalog_current(const uint8_t *q)
{
    return card_present() && le(q+4)==card_change_count() && le(q+8)==book_revision();
}
static unsigned catalog(const uint8_t *q,uint8_t *a)
{
    if(!catalog_current(q))return C_CHANGED;
    unsigned first=q[2],count=book_count();
    if(first>count || q[3])return C_RANGE;
    a[4]=(uint8_t)count;a[5]=(uint8_t)first;a[7]=book_list_cut();
    set32(a+8,book_revision());
    for(unsigned i=first;i<count && i<first+3;i++){
        uint8_t *row=a+12+60*(i-first);
        const char *path=book_list_path(i),*title=book_list_title(i);
        row[1]=255;
        if(!strcmp(path,"BOOK.TXT")){row[0]=TXT;row[1]=0;}
        else for(unsigned kind=ORIGINAL;kind<ORIGINAL_END;kind++){
            if(strcmp(book_list_kind(i),book_ext[kind-ORIGINAL]))continue;
            row[0]=(uint8_t)kind;
            for(unsigned slot=0;slot<8;slot++){
                char name[16];
                if(control_path(name,kind,slot) && matching_name(path,name)){
                    row[1]=(uint8_t)slot;break;
                }
            }
            break;
        }
        unsigned n=(unsigned)strlen(title);
        if(n>52){
            row[3]=1;n=52;
            while(n && (title[n]&0xc0)==0x80)n--;
        }
        row[2]=(uint8_t)n;
        set32(row+4,book_list_bytes(i));memcpy(row+8,title,n);
        a[6]++;
    }
    return catalog_current(q)?C_OK:C_CHANGED;
}
static unsigned acceptable(unsigned type,const uint8_t *p,unsigned n)
{
    if(!n)return C_RANGE;
    if(book_type(type)){
        switch(type-ORIGINAL){
        case 0:case 6:return n>=22 && !memcmp(p,"PK\003\004",4)?C_OK:C_FORMAT;
        case 1:case 2:case 3:case 9:
            return n>=94 && (!memcmp(p+60,"BOOKMOBI",8) || !memcmp(p+60,"TEXtREAd",8))?C_OK:C_FORMAT;
        default:return n>=2 && memcmp(p,"PK",2)?C_OK:C_FORMAT;
        }
    }
    switch(type){
    case PROJECTION:case PHOTO:return ((n==PHOTO_LEGACY && image_valid(p,p+12,n-12)) ||
                        photo_packed_valid(p,n))?C_OK:C_FORMAT;
    case TXT:return book_valid_file(p,n)?C_OK:C_FORMAT;
    case COVER:{
        if(n<COVER_HEADER || memcmp(p,"ICV1",4) || le(p+4)!=badge_crc32(p+8,n-8))return C_FORMAT;
        unsigned w=p[20]+256u*p[21],h=p[22]+256u*p[23],head=COVER_HEADER+p[24]+p[25];
        if(w>COVER_WIDTH || h>COVER_HEIGHT || (!w)!=(!h) || p[24]>COVER_TITLE || !p[24] ||
           p[25]>COVER_AUTHOR || head+((w+7u)/8u)*h!=n || p[26] || p[27])return C_FORMAT;
        uint8_t probe[BOOK_FRONT];int size=storage_head("BOOK.TXT",probe,sizeof probe);
        if(size<=0 || (unsigned)size!=le(p+8) ||
            badge_crc32(probe,size>BOOK_FRONT?BOOK_FRONT:(unsigned)size)!=le(p+12))return C_CHANGED;
        return C_OK;
    }
    case GAME:return igp_check(p,n)?C_OK:C_FORMAT;
    case NFC_FILE:{
        char text[TAG_URL_MAX+1]={0};uint8_t raw[TAG_WRITE_MAX];
        if(n>TAG_URL_MAX || memchr(p,0,n))return C_FORMAT;
        memcpy(text,p,n);
        unsigned kind=!strncmp(text,"https://",8) || !strcmp(text,TAG_CONNECT)?TAG_URI:TAG_TEXT;
        return strncmp(text,"http://",7) && tag_encode(raw,kind,text)?C_OK:C_FORMAT;
    }
    case MODEL:return C_OK; /* Full parse + BSEC probe by the model installer. */
    default:return C_UNSUPPORTED;
    }
}
static bool owns(const uint8_t *q,unsigned peer)
{
    return transfer.p && peer==transfer.peer && q[2]==transfer.type && q[3]==transfer.slot &&
        le(q+8)==transfer.n && le(q+12)==transfer.crc;
}
static void receipt(uint8_t *a,unsigned pos)
{
    set32(a+4,pos);set32(a+8,transfer.n);set32(a+12,transfer.crc);
}
#include "jacket_pack.h"
/* D13 makes one read-only ICJ1/ICJ2 reply from an existing catalogue row.
 * No file path, book text or position write is accepted. Snapshot before
 * D8 streaming so page changes cannot mutate the payload in transit. */
static unsigned jacket_preview(model_t *m,const uint8_t *q,unsigned peer,uint8_t *a,bool *redraw)
{
    unsigned i=q[3];
    if(q[2]!=JACKET_DATA || i>=book_count() || le(q+12)>1u)return C_RANGE;
    if(!catalog_current(q))return C_CHANGED;
    if(transfer.p)return C_OCCUPIED;
    unsigned flags=book_jacket_step(i,1);
    if((flags&BOOK_PREVIEW_DRAW) && m->page==BOOK_PAGE &&
       (m->view==BOOK_LIST || m->view==ROOT))*redraw=true;
    if(!catalog_current(q) || i>=book_count())return C_CHANGED;
    const book_card_t *b=book_jacket(i);
    const char *title=b && b->title[0]?b->title:book_list_title(i);
    const char *author=b?b->author:"";
    unsigned nt=strlen(title),na=strlen(author);
    unsigned w=b && b->pixels?b->width:0,h=b && b->pixels?b->height:0;
    if(!nt || nt>COVER_TITLE || na>COVER_AUTHOR || w>COVER_WIDTH || h>COVER_HEIGHT || (!w)!=(!h))return C_FORMAT;
    unsigned image=((w+7u)/8u)*h,n=COVER_HEADER+nt+na+image;
    uint8_t *p=psram_malloc(n);
    if(!p)return C_MEMORY;
    memset(p,0,COVER_HEADER);
    memcpy(p,"ICJ1",4);
    set32(p+4,le(q+4));set32(p+8,le(q+8));set32(p+12,i);
    set32(p+16,book_list_bytes(i));set32(p+20,w|(h<<16));
    p[24]=(uint8_t)nt;p[25]=(uint8_t)na;
    memcpy(p+COVER_HEADER,title,nt);
    memcpy(p+COVER_HEADER+nt,author,na);
    if(image){
        uint8_t *out=p+COVER_HEADER+nt+na;
        unsigned used=q[12]?jacket_pack(out,b->pixels,image,(w+7u)/8u):0;
        if(used){p[3]='2';n=n-image+used;}
        else memcpy(out,b->pixels,image);
    }
    transfer.p=p;transfer.n=n;transfer.uploading=false;transfer.position=0;
    transfer.epoch=le(q+4);transfer.peer=peer;transfer.type=JACKET_DATA;transfer.slot=i;
    transfer.crc=badge_crc32(p,n);transfer.time=rtos_get_time();
    receipt(a,0);
    return C_OK;
}
static unsigned block(const uint8_t *q,unsigned peer,uint8_t *a)
{
    if(!owns(q,peer))return C_CHANGED;
    if(transfer.spooled)return C_INPUT;
    if(transfer.type==JACKET_DATA && transfer.epoch!=card_change_count())return C_CHANGED;
    unsigned pos=le(q+4);
    if(pos>=transfer.n)return C_RANGE;
    unsigned n=transfer.n-pos;if(n>CHUNK)n=CHUNK;
    if(q[1]==APPEND && transfer.uploading){
        if(pos==transfer.position){
            memcpy(transfer.p+pos,q+16,n);transfer.position+=n;
        }else if(pos+n>transfer.position || memcmp(q+16,transfer.p+pos,n))return C_RANGE;
        receipt(a,transfer.position);
    }else if(q[1]==FETCH && !transfer.uploading){
        memcpy(a+16,transfer.p+pos,n);receipt(a,pos);
    }else return C_INPUT;
    transfer.time=rtos_get_time();return 0;
}
static unsigned file_action(model_t *m,const uint8_t *q,unsigned peer,uint8_t *a,bool *redraw)
{
    char name[16];unsigned op=q[1],type=q[2],slot=q[3],limit=control_path(name,type,slot);
    if(op==CLOSE){
        if(transfer.p && transfer.peer!=peer)return C_OCCUPIED;
        release_buffer();return 0;
    }
    if(op==LIST)return control_list(a);
    if(!limit)return C_INPUT;
    bool project=type==PROJECTION;
    if(project && op!=PUT && op!=COMMIT)return C_UNSUPPORTED;
    if(!project && !card_present())return C_TF;
    if((op==PUT || op==COMMIT || op==REMOVE) && ((type>=AIR_LOG && !project && !book_type(type)) || (op==REMOVE && type==MODEL)))return C_UNSUPPORTED;
    if(op==PUT || op==GET){
        if(transfer.p && transfer.peer!=peer)return C_OCCUPIED;
        release_buffer();
        uint32_t epoch=card_change_count();
        int size=project?-1:storage_size(name);
        if(size< -1)return C_IO;
        if(op==GET && size<=0)return C_MISSING;
        if(op==PUT && size>=0 && (book_type(type) || !(q[4]&1)))return C_OCCUPIED;
        unsigned n=op==GET?(unsigned)size:le(q+8);
        if(!n || n>limit)return C_RANGE;
        bool spool=book_type(type) && op==PUT && q[5]==1;
        if(!spool && n>MAX_LOG)return C_RANGE;
        if(spool && !scan_power_ok(m->status&1u,m->mv))return C_POWER;
        transfer.p=psram_malloc(spool?CONTROL_WINDOW:n);
        transfer.spooled=spool;
        if(!transfer.p)return C_MEMORY;
        transfer.n=n;transfer.type=type;transfer.slot=slot;
        transfer.epoch=epoch;transfer.peer=peer;transfer.uploading=op==PUT;
        transfer.time=rtos_get_time();
        if(op==GET){
            if(!storage_read(name,transfer.p,n) || epoch!=card_change_count()){
                release_buffer();return C_IO;
            }
            transfer.crc=badge_crc32(transfer.p,n);
        }else transfer.crc=le(q+12);
        receipt(a,0);
        if(op==PUT){memcpy(a+16,"B4K1",4);a[20]=spool;}
        return 0;
    }
    if(!owns(q,peer) || (!project && transfer.epoch!=card_change_count()))return C_CHANGED;
    if(!scan_power_ok(m->status&1u,m->mv))return C_POWER;
    if(op==FLUSH_BOOK){
        if(!transfer.spooled || !transfer.uploading || le(q+4)!=transfer.position)return C_INPUT;
        unsigned pos=transfer.flushed,n=transfer.position-pos;
        if(!n || (n!=CONTROL_WINDOW && transfer.position!=transfer.n))return C_RANGE;
        if(!pos && acceptable(type,transfer.p,n))return C_FORMAT;
        if(!control_spool(transfer.tmp,pos,transfer.p,n,transfer.epoch))return C_IO;
        transfer.running=badge_crc_extend(transfer.running,transfer.p,n);
        transfer.time=rtos_get_time();transfer.flushed+=n;
        receipt(a,transfer.flushed);return C_OK;
    }
    if(op==REMOVE){
        if(transfer.uploading || memcmp(q+16,"REMOVE",6))return C_INPUT;
        if(!control_card_write(name,NULL,0,transfer.epoch))return C_IO;
    }else if(op==COMMIT){
        if(!transfer.uploading || transfer.position!=transfer.n)return C_FORMAT;
        if(book_type(type) && storage_size(name)!=-1)return C_OCCUPIED;
        if(transfer.spooled){
            if(transfer.flushed!=transfer.n || transfer.running!=transfer.crc)return C_FORMAT;
            if(!control_spool_finish(transfer.tmp,name,transfer.n,transfer.epoch))return C_IO;
            transfer.tmp[0]=0;
        }else{
            if(badge_crc32(transfer.p,transfer.n)!=transfer.crc)return C_FORMAT;
            unsigned err=acceptable(type,transfer.p,transfer.n);
            if(err)return err;
        }
        if(project){
            app_open_page(m,CARD_PAGE);
            if(m->projection)psram_free(m->projection);
            else{
                if(m->photo_count<2)m->photo_count=2;
                m->ids[m->photo_count-2]=255;
                ++m->photo_count;
            }
            m->projection=transfer.p;transfer.p=NULL;
            m->photo=m->photo_count-1;m->view=ALBUM;*redraw=true;
        }else if(type==MODEL){
            if(!(m->status&1u))return C_POWER;
            uint32_t id=0;
            if(!inference_probe(transfer.p,transfer.n,&id))return C_FORMAT;
            if(storage_install_model(transfer.p,transfer.n,id,transfer.epoch))return C_IO;
            set32(a+16,id);
        }else if(!transfer.spooled && !control_card_write(name,transfer.p,transfer.n,transfer.epoch))return C_IO;
    }else return C_INPUT;
    receipt(a,transfer.position);release_buffer();
    if(type==PHOTO){
        app_photos(m);
        if(m->page==CARD_PAGE){
            for(unsigned i=2;i<m->photo_count;i++)if(m->ids[i-2]==slot)m->photo=i;
            *redraw=true;
        }
    }else if(type==TXT || type==COVER || book_type(type)){
        /* The active document and its saved offsets are independent of
         * the shelf. Never discard a reader for an unrelated upload. */
        bool reading=book_total()!=0;
        if(reading && matching_name(book_list_path(book_choice()),name)){
            book_close();
            if(m->page==BOOK_PAGE){m->view=ROOT;m->focus=0;}
        }
        book_scan();
        if(m->page==BOOK_PAGE){
            if(m->view==BOOK_LIST)m->focus=book_choice();
            *redraw=true;
        }
    }
    return 0;
}

/* Worker copies authenticated data only. The UI task owns removable
 * storage, including flushing a large book window and the final rename. */
unsigned control_push(const uint8_t *q,unsigned peer,const uint8_t *src,unsigned bytes)
{
    unsigned state=IDLE;
    if(!__atomic_compare_exchange_n(&mailbox.state,&state,STREAMING,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))
        return C_BUSY;
    unsigned status=C_CHANGED,pos=le(q+4);
    if(owns(q,peer) && transfer.uploading && q[1]==APPEND && pos==transfer.position){
        unsigned free_bytes=transfer.n-pos;
        if(transfer.spooled) {
            unsigned left=CONTROL_WINDOW-(pos-transfer.flushed);
            if(left<free_bytes)free_bytes=left;
        }
        if(!bytes || bytes>free_bytes)status=C_RANGE;
        else{
            if(src){
                memcpy(transfer.p+(pos-transfer.flushed),src,bytes);
                transfer.position+=bytes;
            }
            transfer.time=rtos_get_time();status=C_OK;
        }
    }
    __atomic_store_n(&mailbox.state,IDLE,__ATOMIC_RELEASE);
    return status;
}
