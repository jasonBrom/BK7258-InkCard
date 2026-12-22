/* Wire op 4/7 acquires one staging buffer in PSRAM. Type and numeric
 * slot, never the remote filename, choose the destination. File reads
 * and writes must start and finish on the same physical card. */
static unsigned control_path(char name[16],unsigned type,unsigned slot)
{
    if(type==PHOTO && slot<100){
        if(slot)snprintf(name,16,"IMG%03u.BIN",slot);else strcpy(name,"BADGE.BIN");
        return BADGE_FB_SIZE+12;
    }
    if(type==GAME && slot<IGP_SLOTS){snprintf(name,16,"G%02u.IGP",slot);return IGP_BYTES;}
    if(slot)return 0;
    switch(type){
    case TXT:strcpy(name,"BOOK.TXT");return MAX_BOOK;
    case COVER:strcpy(name,"BOOK.ICV");return COVER_LIMIT;
    case NFC_FILE:strcpy(name,"NFC.TXT");return TAG_URL_MAX;
    case MODEL:strcpy(name,"GASMODEL.BIN");return AI_OFFSET+AI_LIMIT+4;
    case AIR_LOG:strcpy(name,"AIR2.CSV");return MAX_LOG;
    case CLIMATE_LOG:strcpy(name,"BADGE.CSV");return MAX_LOG;
    default:return 0;
    }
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
        if(n>0){a[30+k/8]|=1u<<(k%8);a[5]++;}
    }
    for(unsigned k=TXT;!err && k<=CLIMATE_LOG;k++){
        if(k==GAME)continue;
        char name[16];control_path(name,k,0);
        int n=storage_size(name);
        if(n>0)set32(a+32+k*4,n);
    }
    storage_read_end();
    if(!card_present() || epoch!=card_change_count())return C_CHANGED;
    set32(a+8,epoch);
    return err;
}
static unsigned acceptable(unsigned type,const uint8_t *p,unsigned n)
{
    if(!n)return C_RANGE;
    switch(type){
    case PHOTO:return n==BADGE_FB_SIZE+12 && image_valid(p,p+12,n-12)?C_OK:C_FORMAT;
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
static unsigned block(const uint8_t *q,unsigned peer,uint8_t *a)
{
    if(!owns(q,peer))return C_CHANGED;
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
    if(!card_present())return C_TF;
    if((op==PUT || op==COMMIT || op==REMOVE) && (type>=AIR_LOG || (op==REMOVE && type==MODEL)))return C_UNSUPPORTED;
    if(op==PUT || op==GET){
        if(transfer.p && transfer.peer!=peer)return C_OCCUPIED;
        release_buffer();
        uint32_t epoch=card_change_count();
        int size=storage_size(name);
        if(size< -1)return C_IO;
        if(op==GET && size<=0)return C_MISSING;
        if(op==PUT && size>=0 && !(q[4]&1))return C_OCCUPIED;
        unsigned n=op==GET?(unsigned)size:le(q+8);
        if(!n || n>limit)return C_RANGE;
        transfer.p=psram_malloc(n);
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
        receipt(a,0);return 0;
    }
    if(!owns(q,peer) || transfer.epoch!=card_change_count())return C_CHANGED;
    if(!scan_power_ok(m->status&1u,m->mv))return C_POWER;
    if(op==REMOVE){
        if(transfer.uploading || memcmp(q+16,"REMOVE",6))return C_INPUT;
        if(!control_card_write(name,NULL,0,transfer.epoch))return C_IO;
    }else if(op==COMMIT){
        if(!transfer.uploading || transfer.position!=transfer.n ||
           badge_crc32(transfer.p,transfer.n)!=transfer.crc)return C_FORMAT;
        unsigned err=acceptable(type,transfer.p,transfer.n);
        if(err)return err;
        if(type==MODEL){
            if(!(m->status&1u))return C_POWER;
            uint32_t id=0;
            if(!inference_probe(transfer.p,transfer.n,&id))return C_FORMAT;
            if(storage_install_model(transfer.p,transfer.n,id,transfer.epoch))return C_IO;
            set32(a+16,id);
        }else if(!control_card_write(name,transfer.p,transfer.n,transfer.epoch))return C_IO;
    }else return C_INPUT;
    receipt(a,transfer.position);release_buffer();
    if(type==PHOTO || type==TXT || type==COVER){
        book_close();app_media(m);*redraw=true;
    }
    return 0;
}
