/* Length-delimited markup tokenizer. No DOM, network, DTD loading, macro
 * execution, external entity expansion, or recursion through nested tags. */
#include "internal.h"

static bool prefix(const byte *s,unsigned n,const char *str)
{
    unsigned len=(unsigned)strlen(str);
    return n>=len && !memcmp(s,str,len);
}
static unsigned until(const byte *s,unsigned n,const char *end)
{
    unsigned m=(unsigned)strlen(end);
    if(n>=m)for(unsigned i=0;i<=n-m;i++)
        if(s[i]==(byte)*end && !memcmp(s+i,end,m))return i;
    return n;
}
static slice_t local(slice_t name)
{
    const byte *colon=memchr(name.p,':',name.n);
    if(!colon)return name;
    unsigned skip=(unsigned)(colon-name.p)+1;
    return (slice_t){name.p+skip,name.n-skip};
}
bool next_tag(xml_t *x,tag_t *tag)
{
    const byte *s=x->p;
    unsigned n=x->n;
    while(x->at<n && !x->bad){
        *tag=(tag_t){0};
        unsigned i=x->at;
        if(s[i]!='<' || i+1==n || space_byte(s[i+1])){
            unsigned start=i++;
            while(i<n && s[i]!='<')i++;
            tag->text=(slice_t){s+start,i-start};
            x->at=i;
            return true;
        }
        if(prefix(s+i,n-i,"<!--") || prefix(s+i,n-i,"<![CDATA[")){
            bool cd=s[i+2]=='[';
            i+=cd?9u:4u;
            unsigned len=until(s+i,n-i,cd?"]]>":"-->");
            if(len==n-i){x->bad=true;return false;}
            x->at=i+len+3;
            if(!cd || !len)continue;
            tag->cdata=true;
            tag->text=(slice_t){s+i,len};
            return true;
        }
        unsigned start=++i;
        byte quote=0;
        while(i<n){
            byte c=s[i];
            if(quote){if(c==quote)quote=0;}
            else if(c=='"' || c=='\'')quote=c;
            else if(c=='>')break;
            i++;
        }
        if(i==n){x->bad=true;return false;}
        x->at=i+1;
        if(start==i || s[start]=='!' || s[start]=='?')continue;
        if(s[start]=='/'){tag->end=true;start++;}
        while(start<i && space_byte(s[start]))start++;
        while(i>start && space_byte(s[i-1]))i--;
        if(i>start && s[i-1]=='/'){tag->empty=true;i--;}
        unsigned j=start;
        while(j<i && !space_byte(s[j]) && s[j]!='/')j++;
        if(j==start)continue;
        tag->name=local((slice_t){s+start,j-start});
        tag->attrs=(slice_t){s+j,i-j};
        return true;
    }
    return false;
}

slice_t attribute(tag_t t,const char *name)
{
    unsigned i=0,n=t.attrs.n;
    const byte *s=t.attrs.p;
    while(i<n){
        while(i<n && (space_byte(s[i]) || s[i]=='='))i++;
        unsigned start=i;
        while(i<n && !space_byte(s[i]) && s[i]!='=')i++;
        slice_t key=local((slice_t){s+start,i-start});
        while(i<n && space_byte(s[i]))i++;
        if(i==n || s[i]!='=')continue;
        i++;
        while(i<n && space_byte(s[i]))i++;
        if(i==n)break;
        byte quote=s[i]=='"' || s[i]=='\''?s[i++]:0;
        start=i;
        while(i<n && (quote?s[i]!=quote:!space_byte(s[i])))i++;
        if(tag_is(key,name))return (slice_t){s+start,i-start};
        if(i<n)i++;
    }
    return (slice_t){0};
}

static unsigned entity(const byte *s,unsigned n,byte encoded[4],unsigned *used)
{
    *used=1;
    *encoded=*s;
    if(*s!='&')return 1;
    unsigned end=1;
    while(end<n && end<16 && s[end]!=';')end++;
    if(end>=n || s[end]!=';' || end<2)return 1;
    uint32_t cp=0;
    if(s[1]=='#'){
        unsigned i=2,base=10;
        if(i<end && fold(s[i])=='x'){base=16;i++;}
        for(;i<end;i++){
            unsigned c=fold(s[i]);
            unsigned v=c>='0' && c<='9'?c-'0':c>='a' && c<='f'?c-'a'+10:99;
            if(v>=base || cp>(0x10ffff-v)/base)return 1;
            cp=cp*base+v;
        }
        if(cp<32 && !space_byte((byte)cp))cp=0;
    }else{
        static const struct {const char *str;uint16_t cp;} known[]={
            {"amp",'&'},{"lt",'<'},{"gt",'>'},{"quot",'"'},{"apos",'\''},{"nbsp",' '},
            {"ensp",' '},{"emsp",0x3000},{"thinsp",' '},{"hellip",0x2026},{"mdash",0x2014},
            {"ndash",0x2013},{"laquo",0xab},{"raquo",0xbb},{"lsquo",0x2018},{"rsquo",0x2019},
            {"ldquo",0x201c},{"rdquo",0x201d},{"copy",0xa9},{"trade",0x2122},{"reg",0xae},
            {"bull",0x2022},{"middot",0xb7},{"times",0xd7},{"shy",0xad},{"euro",0x20ac},
            {"eacute",0xe9},{"auml",0xe4},{"ouml",0xf6},{"uuml",0xfc},{"szlig",0xdf}
        };
        for(unsigned j=0;j<sizeof known/sizeof *known;j++)
            if(tag_is((slice_t){s+1,end-1},known[j].str)){cp=known[j].cp;break;}
    }
    unsigned len=encode_utf8(encoded,cp);
    if(!len){*encoded='&';return 1;}
    *used=end+1;
    return len;
}

bool unescape(slice_t s,char *dst,unsigned capacity)
{
    unsigned n=0;
    if(!capacity)return false;
    for(unsigned i=0;i<s.n;){
        byte bytes[4];
        unsigned used,m=entity(s.p+i,s.n-i,bytes,&used);
        if(!bytes[0] || m>=capacity-n)return false;
        memcpy(dst+n,bytes,m);
        n+=m;
        i+=used;
    }
    dst[n]=0;
    return true;
}
void metadata(char *dst,unsigned cap,slice_t s)
{
    if(!cap || dst[0])return;
    while(s.n && space_byte(*s.p)){s.p++;s.n--;}
    while(s.n && space_byte(s.p[s.n-1]))s.n--;
    if(!s.n || !valid_utf8(s.p,s.n))return;
    if(s.n>=cap){
        s.n=cap-1;
        while(s.n && (s.p[s.n]&0xc0)==0x80)s.n--;
    }
    if(!unescape(s,dst,cap)){dst[0]=0;return;}
    for(unsigned i=0;dst[i];i++)if((byte)dst[i]<32 || dst[i]==127)dst[i]=' ';
}
static bool visible(builder_t *b,slice_t s,bool cdata,bool pre)
{
    const byte *p=s.p;
    for(unsigned i=0;i<s.n;){
        if(p[i]<=32 || p[i]==127){
            if(pre && space_byte(p[i])){if(!extend_text(b,p+i,1))return false;}
            else b->pending_space=true;
            i++;
            continue;
        }
        document_t *d=b->out;
        if(b->heading){
            if(!extend_text(b,"# ",2))return false;
            b->heading=false;
        }else if(b->pending_space && d->length && d->text[d->length-1]!='\n'){
            if(!extend_text(b," ",1))return false;
        }
        b->pending_space=false;
        if(!cdata && p[i]=='&'){
            unsigned used;
            byte tmp[4];
            unsigned n=entity(p+i,s.n-i,tmp,&used);
            if(!extend_text(b,tmp,n))return false;
            i+=used;
        }else{
            unsigned start=i++;
            while(i<s.n && p[i]>32 && p[i]!=127 && (cdata || p[i]!='&'))i++;
            if(!extend_text(b,p+start,i-start))return false;
        }
    }
    return true;
}
static bool skip_tag(slice_t name)
{
    return tag_is(name,"head") || tag_is(name,"style") || tag_is(name,"script") ||
        tag_is(name,"rt") || tag_is(name,"rp") || tag_is(name,"svg") ||
        tag_is(name,"noscript") || tag_is(name,"template") || tag_is(name,"binary") ||
        tag_is(name,"object") || tag_is(name,"iframe") || tag_is(name,"canvas");
}
static bool block(slice_t name)
{
    return tag_is(name,"p") || tag_is(name,"div") || tag_is(name,"li") || tag_is(name,"br") ||
        tag_is(name,"pagebreak") || tag_is(name,"hr") || tag_is(name,"pre") || tag_is(name,"blockquote") ||
        tag_is(name,"section") || tag_is(name,"aside") || tag_is(name,"article") ||
        tag_is(name,"tr") || tag_is(name,"figcaption") || tag_is(name,"dt") || tag_is(name,"dd") ||
        tag_is(name,"subtitle") || tag_is(name,"v") || tag_is(name,"empty-line");
}
/* Resolve IDs against the current spine member, including inline anchors.
 * Never match a duplicate ID from another chapter or follow external links. */
static void note_id(builder_t *b,tag_t tag)
{
    if(!b->window || !b->out->link_count || tag.end)return;
    slice_t id=attribute(tag,"id");
    if(!id.n && tag_is(tag.name,"a"))id=attribute(tag,"name");
    char name[56];
    if(!id.n || !unescape(id,name,sizeof name) || !name[0])return;
    for(unsigned i=0;i<b->out->link_count;i++){
        doc_link_t *v=b->out->links+i;
        if(v->member==b->member && v->part==b->window->index &&
           v->offset==UINT32_MAX && !strcmp(v->fragment,name))v->offset=b->out->length;
    }
}
static void hard_break(builder_t *b)
{
    paragraph(b);
    document_t *d=b->out;
    if(!d->length || (d->link_count && d->links[d->link_count-1].offset==d->length))return;
    doc_link_t *v=doc_new_link(b);
    if(v){v->part=0;v->offset=d->length;}
}
bool markup(builder_t *b,const byte *data,unsigned n,doc_kind_t mode)
{
    if(n>=3 && !memcmp(data,"\xef\xbb\xbf",3)){data+=3;n-=3;}
    xml_t x={.p=data,.n=n};
    tag_t t;
    bool fb=mode==DOC_FB2,word=mode==DOC_DOCX;
    bool by=false,person=false,finished=false,html_title=false;
    bool body=!fb && !word,book_title=false,word_text=false,pre=false,fb_heading=false;
    slice_t skip={0};
    unsigned depth=0;
    paragraph(b);
    while(!b->error && next_tag(&x,&t)){
        slice_t a=t.name;
        if(mode==DOC_HTML && skip.n && tag_is(skip,"head")){
            if(tag_is(a,"title"))html_title=!t.end && !t.empty;
            if(html_title && t.text.n)metadata(b->out->title,sizeof b->out->title,t.text);
            if(tag_is(a,"meta") && tag_is(attribute(t,"name"),"author"))
                metadata(b->out->author,sizeof b->out->author,attribute(t,"content"));
        }
        if(skip.n){
            if(a.n && same(a,skip)){
                if(t.end && !--depth)skip=(slice_t){0};
                else if(!t.end && !t.empty)depth++;
            }
            continue;
        }
        if(t.text.n){
            if(by && person && !finished){
                char *author=b->out->author;
                unsigned at=(unsigned)strlen(author);
                if(at+2u<sizeof b->out->author){
                    if(at)author[at++]=' ';
                    author[at]=0;
                    metadata(author+at,sizeof b->out->author-at,t.text);
                    if(at && !author[at])author[at-1]=0;
                }
            }
            if(book_title)metadata(b->out->title,sizeof b->out->title,t.text);
            if(body && (!word || word_text) && !visible(b,t.text,t.cdata,pre))return false;
            continue;
        }
        bool on=!t.end && !t.empty;
        if(!word && !fb && !t.end)note_id(b,t);
        if(fb && !body && !finished){
            if(tag_is(a,"author")){person=on;if(t.end && *b->out->author)finished=true;}
            if(tag_is(a,"first-name") || tag_is(a,"middle-name") || tag_is(a,"last-name") ||
               tag_is(a,"nickname"))by=on;
        }
        if(tag_is(a,"body")){
            body=on && !(fb && tag_is(attribute(t,"name"),"notes"));
            paragraph(b);
            continue;
        }
        if(fb && tag_is(a,"book-title")){book_title=on;continue;}
        if(!body)continue;
        if(word){
            if(tag_is(a,"t"))word_text=on;
            else if(!t.end && ((tag_is(a,"br") && tag_is(attribute(t,"type"),"page")) ||
                    (tag_is(a,"pagebreakbefore") && !tag_is(attribute(t,"val"),"0") &&
                     !tag_is(attribute(t,"val"),"false"))))hard_break(b);
            else if(tag_is(a,"outlinelvl") && !t.end){
                slice_t level=attribute(t,"val");
                if(level.n==1 && level.p[0]>='0' && level.p[0]<='8')b->heading=true;
            }
            else if(tag_is(a,"p") || tag_is(a,"br") || tag_is(a,"cr"))paragraph(b);
            else if(tag_is(a,"tab"))b->pending_space=true;
            else if(tag_is(a,"pstyle")){
                slice_t style=attribute(t,"val");
                if((style.n>=7 && tag_is((slice_t){style.p,7},"heading")) ||
                   tag_is(style,"title"))b->heading=true;
            }else if(on && (tag_is(a,"del") || tag_is(a,"drawing") || tag_is(a,"object"))){
                skip=a;depth=1;
            }
            continue;
        }
        if(on && skip_tag(a)){skip=a;depth=1;continue;}
        if(!t.end && mode!=DOC_EPUB && tag_is(a,"pagebreak"))hard_break(b);
        if(tag_is(a,"pre"))pre=on;
        if(tag_is(a,"title") && fb){fb_heading=on;paragraph(b);b->heading=on;continue;}
        if(a.n==2 && fold(a.p[0])=='h' && a.p[1]>='1' && a.p[1]<='6'){
            paragraph(b);b->heading=on;
        }else if(block(a)){
            paragraph(b);
            if(fb_heading && on)b->heading=true;
        }else if(tag_is(a,"td") || tag_is(a,"th"))b->pending_space=true;
    }
    paragraph(b);
    if(x.bad)return fail(b,DOC_DAMAGED);
    return !b->error;
}
