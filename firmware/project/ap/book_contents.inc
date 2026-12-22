/* Index byte offsets, not copied headings or page numbers. A font-size
 * change reuses the same contents list with the new page boundaries. */
enum { BOOK_HEADINGS=4096, MAX_TITLE_CHARS=64 };
static bool book_space(unsigned cp)
{
    return cp==' ' || cp=='\t' || ink_separator(cp);
}
static bool book_num(unsigned cp)
{
    if((cp>='0' && cp<='9') || (cp>=0xff10 && cp<=0xff19))return true;
    switch(cp){
    case 0x96f6:case 0x3007:case 0x4e00:case 0x4e8c:case 0x4e24:case 0x5169:
    case 0x4e09:case 0x56db:case 0x4e94:case 0x516d:case 0x4e03:case 0x516b:
    case 0x4e5d:case 0x5341:case 0x767e:case 0x5343:case 0x4e07:case 0x842c:
        return true;
    default:return false;
    }
}
static unsigned skip_blanks(unsigned at,unsigned max_chars)
{
    const uint8_t *p=reader.data;
    while(at<reader.pos.size && max_chars-- && book_space(ink_scalar(p+at)))
        at+=rune_bytes(p[at]);
    return at;
}
static bool chinese_heading(unsigned after)
{
    const uint8_t *s=reader.data;
    unsigned at=skip_blanks(after,3),digits=0;
    for(;at<reader.pos.size && digits<12u;digits++){
        if(!book_num(ink_scalar(s+at)))break;
        at+=rune_bytes(s[at]);
    }
    if(!digits)return false;
    at=skip_blanks(at,3);
    if(at>=reader.pos.size)return false;
    switch(ink_scalar(s+at)){
    case 0x7ae0:case 0x5377:case 0x90e8:case 0x7bc7:case 0x56de:
    case 0x8282:case 0x7bc0:case 0x96c6:return true;
    default:return false;
    }
}
static bool chapter_prefix(unsigned at)
{
    const uint8_t *s=reader.data+at;
    unsigned n=reader.pos.size-at;
    if(*s=='#'){
        unsigned c=1;
        while(c<n && c<6 && s[c]=='#')c++;
        return c<n && book_space(ink_scalar(s+c)) && skip_blanks(at+c,8)<reader.pos.size;
    }
    if(*s=='c' || *s=='C'){
        if(n<9u)return false;
        for(unsigned i=1;i<7;i++)if((s[i]|32u)!=(unsigned)"chapter"[i])return false;
        if(!book_space(ink_scalar(s+7)))return false;
        unsigned j=skip_blanks(at+7,6);
        if(j>=reader.pos.size)return false;
        unsigned cp=ink_scalar(reader.data+j);
        if(book_num(cp))return true;
        unsigned start=j;
        while(j<reader.pos.size && j-start<=12u && reader.data[j]<128 &&
              strchr("IVXLCDMivxlcdm",(int)reader.data[j]))++j;
        if(j==start || j-start>12)return false;
        if(j==reader.pos.size)return true;
        cp=ink_scalar(reader.data+j);
        return book_space(cp) || ink_break(cp) || cp==10 || cp==13 || cp=='.' || cp==':' || cp==0xff1a;
    }
    return *s==0xe7 && ink_scalar(s)==0x7b2cu && chinese_heading(at+3);
}
/* The Kindle converter may append a printed contents page containing the
 * same heading text as the body. Keep every byte (including bookmarks).
 * Only suppress navigation duplicates after an explicit TOC heading and
 * an exact run of at least two titles. Never deduplicate ordinary chapters. */
typedef struct { unsigned at,end; } line_span_t;
static line_span_t title_span(unsigned at)
{
    const uint8_t *p=reader.data;
    unsigned n=reader.pos.size;
    while(at<n && (p[at]=='#' || p[at]==' ' || p[at]=='\t'))at++;
    unsigned end=at;
    while(end<n && p[end]!='\n' && p[end]!='\r' && end-at<=4u*MAX_TITLE_CHARS)end++;
    return (line_span_t){at,end};
}
static bool printed_heading(unsigned at)
{
    static const char *const tags[]={"table of contents","contents","目录","目 录","目錄","目 錄"};
    line_span_t l=title_span(at);
    for(unsigned i=0;i<sizeof tags/sizeof *tags;i++){
        unsigned len=(unsigned)strlen(tags[i]);
        if(l.end-l.at!=len)continue;
        unsigned j=0;
        for(;j<len;j++){
            uint8_t c=reader.data[l.at+j];
            if(c>='A' && c<='Z')c+=32;
            if(c!=(uint8_t)tags[i][j])break;
        }
        if(j==len)return true;
    }
    return false;
}
static unsigned after_line(unsigned at)
{
    const uint8_t *p=reader.data;
    unsigned i=title_span(at).end;
    while(i<reader.pos.size && (p[i]=='\r' || p[i]=='\n' || p[i]==' ' || p[i]=='\t'))i++;
    return i;
}
static bool equal_title(unsigned i,unsigned j)
{
    line_span_t a=title_span(reader.headings[i]),b=title_span(reader.headings[j]);
    return a.end-a.at==b.end-b.at && !memcmp(reader.data+a.at,reader.data+b.at,a.end-a.at);
}
static void collapse_printed_contents(void)
{
    if(!reader.toc || reader.sections<4 || reader.no_index)return;
    unsigned at=reader.toc-1,before=0,total=reader.sections;
    while(before<total && reader.headings[before]<at)before++;
    unsigned start=before+(before<total && reader.headings[before]==at);
    unsigned n=0,pos=after_line(at);
    while(start+n<total && reader.headings[start+n]==pos){
        pos=after_line(pos);n++;
    }
    if(n>=2 && pos==reader.pos.size && n<=before && start+n==total){
        for(unsigned i=0;i<n;i++)if(!equal_title(before-n+i,start+i))return;
        reader.sections=before;
    }else if(!before && n>=3){
        /* A front table ends when its first title occurs again. */
        for(unsigned k=2;k<n && start+2*k<=total;k++){
            if(!equal_title(start,start+k))continue;
            for(unsigned i=1;i<k;i++)if(!equal_title(start+i,start+k+i))return;
            reader.sections=total-start-k;
            memmove(reader.headings,reader.headings+start+k,reader.sections*sizeof *reader.headings);
            return;
        }
    }
}
/* One plus the UTF-8 offset lets the first line be a title. Layout
 * lookahead requests the body offset and leaves the index alone. */
static unsigned chapter_title(unsigned at,unsigned *after)
{
    const uint8_t *p=reader.data;
    uint8_t c=p[at];
    if(c<128 && c!='#' && c!='T' && c!='t' && c!='c' && c!='C' && c!=' ' && c!='\t')return 0;
    bool begins=at==reader.first || p[at-1]=='\n' || p[at-1]=='\r' ||
        (at>=3 && p[at-3]==0xe2 && p[at-2]==0x80 && (p[at-1]==0xa8 || p[at-1]==0xa9));
    if(!begins)return 0;
    at=skip_blanks(at,12);
    if(at>=reader.pos.size)return 0;
    if(!after && (p[at]=='#' || p[at]=='T' || p[at]=='t' || p[at]=='C' || p[at]=='c' || p[at]==0xe7) &&
       printed_heading(at))reader.toc=at+1;
    bool candidate=chapter_prefix(at);
    /* Also allow common short, standalone titles. */
    unsigned lead=p[at];
    if(!candidate && (lead<0xe4 || lead>0xe9))return 0;
    unsigned end=at,count=0,visible=0,body=0,last=at;
    while(end<reader.pos.size){
        unsigned cp=ink_scalar(p+end);
        if(cp=='\n' || cp=='\r' || ink_break(cp))break;
        if(++count>(candidate?MAX_TITLE_CHARS:10u))return 0;
        end+=rune_bytes(p[end]);
        if(!book_space(cp) && !ink_ignorable(cp)){
            visible++;last=end;
            if(cp!='#')body++;
        }
    }
    if(!visible || !body)return 0;
    if(!candidate){
        static const char *const named[]={"序","序言","自序","前言","楔子","引子","后记","後記","尾声","尾聲","番外",
                                          "山路","入林","湖畔"};
        unsigned n=(unsigned)(sizeof named/sizeof *named);
        if(reader.allocation)n-=3;
        for(unsigned i=0;i<n;i++){
            if(last-at==strlen(named[i]) && !memcmp(p+at,named[i],last-at)){candidate=true;break;}
        }
        if(!candidate)return 0;
    }
    if(after){
        if(end<reader.pos.size){
            unsigned cp=ink_scalar(p+end);
            end+=rune_bytes(p[end]);
            if(cp=='\r' && end<reader.pos.size && p[end]=='\n')++end;
        }
        *after=end;
    }
    return at+1;
}

static void chapter_check(unsigned start)
{
    unsigned title=chapter_title(start,NULL);
    if(!title)return;
    unsigned at=title-1;
    if(!reader.headings)reader.headings=psram_malloc(BOOK_HEADINGS*sizeof(*reader.headings));
    if(!reader.headings || reader.sections>=BOOK_HEADINGS){
        reader.no_index=true;return;
    }
    reader.headings[reader.sections++]=at;
}
unsigned book_sections(void){return reader.sections;}
bool book_partial_index(void){return reader.no_index;}
unsigned book_section(unsigned i,char title[BOOK_LINE_CAP])
{
    if(title)title[0]=0;
    if(i>=reader.sections || !reader.total)return 0;
    unsigned at=reader.headings[i],page=page_at(at)+1;
    if(!title)return page;
    const uint8_t *p=reader.data;
    if(p[at]=='#'){
        while(at<reader.pos.size && p[at]=='#')at++;
        at=skip_blanks(at,12);
    }
    unsigned used=0;
    bool blank=false;
    while(at<reader.pos.size){
        unsigned cp=ink_scalar(p+at),len=rune_bytes(p[at]);
        if(cp=='\n' || cp=='\r' || ink_break(cp))break;
        if(book_space(cp))blank=used>0;
        else if(!ink_ignorable(cp)){
            if(used+len+(blank?1u:0u)>=BOOK_LINE_CAP)break;
            if(blank)title[used++]=' ';
            memcpy(title+used,p+at,len);
            used+=len;blank=false;
        }
        at+=len;
    }
    title[used]=0;
    return page;
}
/* Return index of first chapter starting on or after this page, or
 * reader.sections. More than one heading may share a short page. */
unsigned book_first_section(unsigned page)
{
    if(!page || !reader.total)return 0;
    if(page>reader.total)return reader.sections;
    unsigned lo=0,hi=reader.sections,begin=reader.pages[page-1];
    while(lo<hi){
        unsigned i=lo+(hi-lo)/2;
        if(reader.headings[i]<begin)lo=i+1;
        else hi=i;
    }
    return lo;
}
