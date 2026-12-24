/* The shelf reads one sector at insertion. Even a 2 MiB TXT is not
 * paginated or reopened while the user is just moving past the cover.
 * Optional ICV1 supplies a title, author, and a packed, aspect-fitted
 * bitmap. Metadata never controls a filesystem path. */
static book_card_t front;
static uint8_t *card_alloc;
static uint32_t card_crc;
static char card_fallback[COVER_TITLE+1];
const book_card_t *book_card(void){return &front;}
const char *book_name(void)
{
    return *reader.name?reader.name:"BOOK.TXT";
}
static unsigned card_u16(const uint8_t *p){return p[0]|((unsigned)p[1]<<8);}
static uint32_t card_u32(const uint8_t *p){return card_u16(p)|((uint32_t)card_u16(p+2)<<16);}
static void card_clear_art(void)
{
    if(card_alloc)psram_free(card_alloc);
    card_alloc=NULL;
    front.pixels=NULL;front.tone=NULL;
    front.custom=false;
    front.width=front.height=0;
    front.author[0]=0;
    memcpy(front.title,card_fallback,sizeof front.title);
}
static bool card_line(const uint8_t *p,unsigned n)
{
    unsigned br=0;
    return n && !memchr(p,'\t',n) && check_text(p,n,&br,false) && br==0;
}
static void card_title(const uint8_t *p,unsigned n,bool complete)
{
    unsigned start=(n>=3 && !memcmp(p,"\xef\xbb\xbf",3))?3u:0u;
    while(start<n && (p[start]=='\r' || p[start]=='\n' || p[start]==' ' || p[start]=='\t'))start++;
    if(start<n && p[start]=='#'){
        while(start<n && p[start]=='#')start++;
        while(start<n && p[start]==' ')start++;
    }
    unsigned stop=start;
    while(stop<n && p[stop]!='\r' && p[stop]!='\n')stop++;
    if(stop==n && !complete)return;
    while(stop>start && (p[stop-1]==' ' || p[stop-1]=='\t'))stop--;
    if(stop-start>COVER_TITLE || !card_line(p+start,stop-start))return;
    /* Do not show the opening paragraph in place of an unnamed book. */
    for(unsigned i=start;i<stop;i++)
        if(p[i]=='!' || p[i]=='?' || p[i]==';' ||
           (p[i]==0xe3 && stop-i>=3 && p[i+1]==0x80 && p[i+2]==0x82))return;
    memcpy(card_fallback,p+start,stop-start);
    card_fallback[stop-start]=0;
}
static void card_verify_open(uint32_t crc)
{
    if(front.custom && crc!=card_crc)card_clear_art();
}
void book_catalog(const uint8_t *head,int length)
{
    card_clear_art();
    memset(&front,0,sizeof front);
    if(length==-1 || length==-2)return;
    if(!head || length<=0 || length>DOC_MAX_SOURCE){front.invalid=true;return;}
    if(length>MAX_FILE){
        front.bytes=(unsigned)length;
        strcpy(card_fallback,"BOOK.TXT");strcpy(front.title,card_fallback);return;
    }
    unsigned n=length>BOOK_FRONT?BOOK_FRONT:(unsigned)length;
    front.bytes=(unsigned)length;
    strcpy(card_fallback,"BOOK.TXT");
    card_title(head,n,n==front.bytes);
    strcpy(front.title,card_fallback);
    int size=storage_size("BOOK.ICV");
    if(size<=COVER_HEADER || size>COVER_LIMIT)return;
    uint8_t *p=psram_malloc((unsigned)size);
    if(!p)return;
    if(!storage_read("BOOK.ICV",p,(unsigned)size) || memcmp(p,"ICV1",4) ||
       card_u32(p+4)!=badge_crc32(p+8,(unsigned)size-8u) || card_u32(p+8)!=front.bytes ||
       card_u32(p+12)!=badge_crc32(head,n) || p[26] || p[27])goto reject;
    unsigned w=card_u16(p+20),h=card_u16(p+22),nt=p[24],na=p[25],start=COVER_HEADER+nt+na;
    if(w>COVER_WIDTH || h>COVER_HEIGHT || (!w)!=(!h) || nt>COVER_TITLE || na>COVER_AUTHOR ||
       start+((w+7u)/8u)*h!=(unsigned)size ||
       !card_line(p+COVER_HEADER,nt) || (na && !card_line(p+COVER_HEADER+nt,na)))goto reject;
    card_crc=card_u32(p+16);
    if(n==front.bytes && card_crc!=badge_crc32(head,n))goto reject;
    memcpy(front.title,p+COVER_HEADER,nt);
    front.title[nt]=0;
    memcpy(front.author,p+COVER_HEADER+nt,na);
    front.author[na]=0;
    front.custom=true;
    front.width=w;
    front.height=h;
    if(w){card_alloc=p;front.pixels=p+start;return;}
reject:
    psram_free(p);
}
