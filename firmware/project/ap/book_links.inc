/* Keep navigation independent of detected prose headings. Short chapters
 * can share a screen, and a chapter can start in another decompression
 * window. Only resolve byte positions in the current, validated text. */
unsigned book_links(void){return reader.link_count;}
bool book_links_cut(void){return reader.link_cut;}
bool book_from_publisher(void){return reader.item.kind==DOC_EPUB;}
static unsigned link_offset(const doc_link_t *v)
{
    if(v->part!=reader.window.index || v->offset>=reader.pos.size)return UINT32_MAX;
    unsigned p=v->offset<reader.first?reader.first:v->offset;
    while(p<reader.pos.size && (reader.data[p]=='\n'||reader.data[p]=='\r'))p++;
    return usable_offset(p)?p:UINT32_MAX;
}
unsigned book_link(unsigned index,char title[BOOK_LINE_CAP])
{
    if(title)title[0]=0;
    if(index>=reader.link_count)return 0;
    const doc_link_t *v=reader.links+index;
    unsigned at=link_offset(v);
    if(title){
        if(v->label[0])strcpy(title,v->label);
        else if(at!=UINT32_MAX)line_end(at,title);
        if(!*title)snprintf(title,BOOK_LINE_CAP,"分页 %u",index+1u);
    }
    return v->part+1u;
}
unsigned book_link_focus(void)
{
    unsigned best=0,nearest=0;
    for(unsigned i=0;i<reader.link_count;i++){
        const doc_link_t *v=reader.links+i;
        if(v->part<reader.window.index){if(!nearest)best=i;continue;}
        unsigned at=link_offset(v);
        if(at!=UINT32_MAX && page_at(at)<=reader.page && at+1>nearest){
            nearest=at+1;best=i;
        }
    }
    return best;
}
bool book_follow(unsigned index)
{
    if(index>=reader.link_count || reader.detached)return false;
    doc_link_t key=reader.links[index];
    unsigned old_part=reader.window.index,old_page=reader.page;
    if(key.part!=reader.window.index){
        if(key.part>=reader.window.count || !switch_to(key.part,0,&key))return false;
        paginate();
        for(index=0;index<reader.link_count;index++){
            doc_link_t *entry=reader.links+index;
            if(entry->part==key.part && entry->member==key.member &&
               !strcmp(entry->fragment,key.fragment))break;
        }
    }
    if(index>=reader.link_count)return false;
    unsigned at=link_offset(reader.links+index);
    if(at==UINT32_MAX)return false;
    locate(at);
    reader.backward=key.part<old_part || (key.part==old_part && reader.page<old_page);
    reader.dirty=true;
    return true;
}

/* Skip all entries already on screen. Never inflate multiple parts for
 * one key, even if the publisher provided invalid destinations. */
bool book_near_link(int direction)
{
    if(!reader.total || !direction || reader.detached)return false;
    for(unsigned i=0;i<reader.link_count;i++){
        unsigned k=direction>0?i:reader.link_count-1u-i;
        const doc_link_t *v=reader.links+k;
        if(v->part==reader.window.index){
            unsigned p=link_offset(v);
            if(p==UINT32_MAX)continue;
            unsigned page=page_at(p);
            if(direction>0?page<=reader.page:page>=reader.page)continue;
        }else if(direction>0?v->part<reader.window.index:v->part>reader.window.index)continue;
        return book_follow(k);
    }
    return false;
}
