/* Central-directory ZIP reader for EPUB and DOCX. Only selected members
 * are inflated. Even book-relative URLs never reach the filesystem. */
#include "internal.h"
#include "zreader.h"
enum { ZIP_FILES=8192, ZIP_SLOTS=16384, ZIP_DIRECTORY=2*1024*1024,
       ZIP_WORK=16384, PATH_BYTES=768, SPINE_LIMIT=4096, ITEM_SLOTS=8192 };
typedef struct {
    builder_t *b;
    byte *dir;
    const byte **index;
    unsigned dir_off,budget;
    byte work[ZIP_WORK];
    char base[PATH_BYTES],name[PATH_BYTES],raw[PATH_BYTES];
} archive_t;
typedef struct {slice_t id,href;bool picture,svg;} item_t;

static unsigned hash(slice_t s)
{
    uint32_t h=2166136261u;
    for(unsigned i=0;i<s.n;i++)h=(h^s.p[i])*16777619u;
    return h;
}
static slice_t member(const byte *record){return (slice_t){record+46,le16(record+28)};}
static const byte **lookup(archive_t *a,slice_t name)
{
    unsigned i=hash(name)%ZIP_SLOTS;
    while(a->index[i] && !same(member(a->index[i]),name))i=(i+1)%ZIP_SLOTS;
    return a->index+i;
}
static const byte *find(archive_t *a,const char *name)
{
    return *lookup(a,(slice_t){(const byte *)name,(unsigned)strlen(name)});
}
/* The ZIP comment can be 65535 bytes. The common short-comment case
 * fits in a few sectors of the existing inflate buffer. Read the rest
 * only if needed, including signatures that straddle the first read. */
enum { END_BYTES=22, END_LIMIT=END_BYTES+65535, TAIL_BYTES=4096 };
static bool zip_end(archive_t *a,unsigned start,byte end[END_BYTES],unsigned *end_at)
{
    builder_t *b=a->b;
    unsigned size=b->src->size,have=size-start,limit=size>END_LIMIT?END_LIMIT:size;
    byte *tail=a->work;
    if(!fetch(b,start,tail,have))return false;
    unsigned count=have,scan=have-END_BYTES+1;
    for(;;){
        while(scan){
            unsigned i=--scan;
            if(le32(tail+i)!=0x06054b50 || le16(tail+i+20)!=count-i-END_BYTES)continue;
            memcpy(end,tail+i,END_BYTES);
            *end_at=size-count+i;
            if(tail!=a->work)doc_free(tail);
            return true;
        }
        if(count==limit)break;
        scan=limit-count;
        tail=allocate(b,limit);
        if(!tail)return false;
        if(!fetch(b,size-limit,tail,scan)){doc_free(tail);return false;}
        memcpy(tail+scan,a->work,have);
        count=limit;
    }
    bool compound=count==size && !memcmp(tail,"\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1",8);
    if(tail!=a->work)doc_free(tail);
    return fail(b,compound?DOC_LOCKED:DOC_DAMAGED);
}
static bool directory(archive_t *a)
{
    builder_t *b=a->b;
    unsigned size=b->src->size;
    if(size<END_BYTES)return fail(b,DOC_DAMAGED);
    unsigned start=size>TAIL_BYTES?(size-TAIL_BYTES)&~511u:0,end_at=0;
    byte end[END_BYTES];
    if(!zip_end(a,start,end,&end_at))return false;
    unsigned files=le16(end+10),n=le32(end+12),at=le32(end+16);
    if(le32(end+4) || le16(end+8)!=files || !files || !fits(at,n,end_at))
        return fail(b,DOC_DAMAGED);
    if(n>ZIP_DIRECTORY || files>ZIP_FILES)return fail(b,DOC_LIMIT);
    a->dir_off=at;
    a->dir=allocate(b,n);
    a->index=(const byte **)allocate(b,ZIP_SLOTS*sizeof *a->index);
    /* Keep the overlap out of the I/O budget. If all records are in
     * the tail, avoid a backward FAT seek altogether. */
    unsigned prefix=at<start?start-at:0;
    if(prefix>n)prefix=n;
    if(!a->index || !fetch(b,at,a->dir,prefix))return false;
    if(prefix<n)memcpy(a->dir+prefix,a->work+(at+prefix-start),n-prefix);
    memset(a->index,0,ZIP_SLOTS*sizeof *a->index);
    for(unsigned i=0,pos=0;i<files;i++){
        if(!(i%32u) && doc_stopped(b->stop))return fail(b,DOC_IO);
        if(!fits(pos,46,n))return fail(b,DOC_DAMAGED);
        const byte *rec=a->dir+pos;
        unsigned span=46u+le16(rec+28)+le16(rec+30)+le16(rec+32);
        if(le32(rec)!=0x02014b50 || !fits(pos,span,n) || le16(rec+34))return fail(b,DOC_DAMAGED);
        slice_t s=member(rec);
        if(!s.n || memchr(s.p,0,s.n))return fail(b,DOC_DAMAGED);
        const byte **slot=lookup(a,s);
        if(*slot)return fail(b,DOC_DAMAGED);
        *slot=rec;
        pos+=span;
    }
    return true;
}
static bool inflate_entry(archive_t *a,unsigned offset,unsigned bytes,byte *out,unsigned n)
{
    builder_t *b=a->b;
    z_stream z={.zalloc=znew,.zfree=zdelete,.next_out=out,.avail_out=n+1};
    int status=inflateInit2(&z,-MAX_WBITS);
    if(status!=Z_OK)return fail(b,DOC_NOMEM);
    while(status==Z_OK){
        if(!z.avail_in && bytes){
            unsigned take=bytes>ZIP_WORK?ZIP_WORK:bytes;
            if(!fetch(b,offset,a->work,take))break;
            offset+=take;
            bytes-=take;
            z.avail_in=take;
            z.next_in=a->work;
        }
        status=inflate(&z,Z_NO_FLUSH);
    }
    bool done=status==Z_STREAM_END && !bytes && !z.avail_in && z.total_out==n;
    inflateEnd(&z);
    if(!done)return fail(b,status==Z_MEM_ERROR?DOC_NOMEM:DOC_DAMAGED);
    return true;
}
static byte *extract(archive_t *a,const byte *rec,unsigned limit,unsigned *length)
{
    builder_t *b=a->b;
    if(!rec){fail(b,DOC_DAMAGED);return NULL;}
    unsigned method=le16(rec+10),offset=le32(rec+42),data=le32(rec+20),n=le32(rec+24);
    *length=n;
    if(le16(rec+8)&0x41u){fail(b,DOC_LOCKED);return NULL;}
    if(method && method!=8){fail(b,DOC_CODEC);return NULL;}
    if(n>limit || n>a->budget || data>limit+65536u){fail(b,DOC_LIMIT);return NULL;}
    a->budget-=n;
    byte header[30];
    if(!fetch(b,offset,header,sizeof header))return NULL;
    unsigned skip=30u+le16(header+26)+le16(header+28);
    unsigned namelen=le16(rec+28);
    if(le32(header)!=0x04034b50 || le16(header+8)!=method || le16(header+6)&0x41u ||
       namelen!=le16(header+26) || namelen>ZIP_WORK || !fits(offset,skip,a->dir_off) ||
       !fits(offset+skip,data,a->dir_off) || (!method && data!=n) ||
       !fetch(b,offset+30u,a->work,namelen) || memcmp(a->work,rec+46,namelen)){
        fail(b,DOC_DAMAGED);return NULL;
    }
    byte *out=allocate(b,n+1);
    if(!out)return NULL;
    bool ok=method?inflate_entry(a,offset+skip,data,out,n):fetch(b,offset+skip,out,n);
    if(!ok || crc32(0,out,n)!=le32(rec+16)){
        doc_free(out);fail(b,DOC_DAMAGED);return NULL;
    }
    out[n]=0;
    return out;
}

static int hexit(byte c)
{
    if(c>='0' && c<='9')return c-'0';
    if(fold(c)>='a' && fold(c)<='f')return (int)fold(c)-'a'+10;
    return -1;
}
/* Use a directory length inside name, never a host / FAT path. */
static bool relative_to(archive_t *a,slice_t href,unsigned pos)
{
    if(!href.n || !unescape(href,a->raw,PATH_BYTES))return false;
    char *s=a->raw;
    for(unsigned i=0,j=0;;){
        byte c=(byte)s[i++];
        if(!c || c=='?' || c=='#'){s[j]=0;break;}
        if(c=='%'){
            int hi=hexit((byte)s[i]);
            if(hi<0)return false;
            int lo=hexit((byte)s[i+1]);
            if(lo<0)return false;
            i+=2;
            c=(byte)(16*hi+lo);
        }
        if(c<32 || c==':' || c=='\\')return false;
        s[j++]=(char)c;
    }
    if(*s=='/' || !*s)return false;
    while(*s){
        char *end=strchr(s,'/');
        unsigned length=end?(unsigned)(end-s):(unsigned)strlen(s);
        if(length==2 && s[0]=='.' && s[1]=='.'){
            if(!pos)return false;
            pos--;
            while(pos && a->name[pos-1]!='/')pos--;
        }else if(length && !(length==1 && s[0]=='.')){
            if(length+pos+(end!=NULL)>=PATH_BYTES)return false;
            memcpy(a->name+pos,s,length);
            pos+=length;
            if(end)a->name[pos++]='/';
        }
        if(!end)break;
        s=end+1;
    }
    a->name[pos]=0;
    return pos!=0;
}

static bool resolve(archive_t *a,slice_t href)
{
    unsigned pos=(unsigned)strlen(a->base);
    memcpy(a->name,a->base,pos);
    return relative_to(a,href,pos);
}
static bool token(slice_t tokens,const char *word)
{
    unsigned i=0;
    while(i<tokens.n){
        if(space_byte(tokens.p[i])){i++;continue;}
        unsigned start=i;
        while(i<tokens.n && !space_byte(tokens.p[i]))i++;
        if(tag_is((slice_t){tokens.p+start,i-start},word))return true;
    }
    return false;
}
static item_t *slot(item_t *items,slice_t id)
{
    unsigned at=hash(id)%ITEM_SLOTS;
    while(items[at].id.n && !same(id,items[at].id))at=(at+1)%ITEM_SLOTS;
    return items+at;
}
static bool package_path(archive_t *a)
{
    unsigned n;
    byte *xml=extract(a,find(a,"META-INF/container.xml"),65536,&n);
    if(!xml)return false;
    xml_t x={xml,n,0,false};
    tag_t t;
    bool found=false;
    while(next_tag(&x,&t)){
        if(!t.end && tag_is(t.name,"rootfile")){
            slice_t value=attribute(t,"full-path");
            if(!value.n || !resolve(a,value))break;
            found=true;
            if(tag_is(attribute(t,"media-type"),"application/oebps-package+xml"))break;
        }
    }
    doc_free(xml);
    if(!found || x.bad)return fail(a->b,DOC_DAMAGED);
    return true;
}
/* EPUB allows font-only obfuscation. No fonts are opened. Reject protected
 * or ambiguous resources instead of trying to interpret them as markup. */
static bool clear_book(archive_t *a)
{
    const byte *enc=find(a,"META-INF/encryption.xml");
    if(!enc)return true;
    unsigned n;
    byte *xml=extract(a,enc,256*1024,&n);
    if(!xml)return false;
    xml_t x={xml,n,0,false};
    tag_t t;
    bool fonts=false,ok=true;
    while(next_tag(&x,&t)){
        if(t.end || !tag_is(t.name,"cipherreference"))continue;
        slice_t name=attribute(t,"uri");
        if(name.n<5){ok=false;break;}
        slice_t ext={name.p+name.n-4,4};
        if(!tag_is(ext,".ttf") && !tag_is(ext,".otf") && !tag_is(ext,".ttc") &&
           !tag_is(ext,"woff") && !tag_is(ext,"off2")){ok=false;break;}
        fonts=true;
    }
    doc_free(xml);
    if(!ok || !fonts || x.bad)return fail(a->b,DOC_LOCKED);
    return true;
}
static bool chapter(archive_t *a,item_t item)
{
    if(!item.href.n || !resolve(a,item.href))return fail(a->b,DOC_DAMAGED);
    if(item.svg || item.picture)return true;
    unsigned n;
    byte *html=extract(a,find(a,a->name),DOC_MAX_TEXT,&n);
    if(!html)return false;
    bool ok;
    if(n>=2 && (le16(html)==0xfeff || be16(html)==0xfeff))
        ok=legacy_text(a->b,(slice_t){html+2,n-2},true,le16(html)==0xfeff?1200u:1201u);
    else if(!valid_utf8(html,n))ok=fail(a->b,DOC_ENCODING);
    else ok=markup(a->b,html,n,DOC_EPUB);
    doc_free(html);
    return ok;
}
/* Accept a single, local image inside a declared EPUB 2 title page
 * or an SVG wrapper. Do not render scripts, follow links or recurse. */
static void jacket(archive_t *a,const byte *rec,bool wrapper)
{
    if(!rec || a->b->out->cover || a->b->error || le32(rec+24)>1024u*1024u)return;
    unsigned n;
    byte *p=extract(a,rec,1024*1024,&n);
    const byte *nested=NULL;
    if(p){
        if(n>=4 && (p[0]==0xff || p[0]==0x89))doc_thumbnail(a->b,p,n);
        else if(wrapper && n<=128*1024){
            xml_t x={p,n,0,false};
            tag_t t;
            while(next_tag(&x,&t)){
                if(t.end)continue;
                slice_t link={0};
                if(tag_is(t.name,"img"))link=attribute(t,"src");
                else if(tag_is(t.name,"image"))link=attribute(t,"href");
                if(!link.n)continue;
                char *slash=strrchr(a->name,'/');
                unsigned dir=slash?(unsigned)(slash-a->name)+1:0;
                if(relative_to(a,link,dir))nested=find(a,a->name);
                break;
            }
        }
        doc_free(p);
    }
    /* An unsupported image is a text-only book. Never hide an I/O error. */
    if(a->b->error!=DOC_IO)a->b->error=DOC_OK;
    if(nested && nested!=rec)jacket(a,nested,false);
}
static bool cover_filename(slice_t href)
{
    unsigned first=href.n;
    while(first && href.p[first-1]!='/')--first;
    slice_t leaf={href.p+first,href.n-first};
    return tag_is(leaf,"cover.jpg") || tag_is(leaf,"cover.jpeg") || tag_is(leaf,"cover.png");
}
#include "navigation.inc"
static bool epub(archive_t *a,item_t *items)
{
    if(!clear_book(a) || !package_path(a))return false;
    builder_t *b=a->b;
    unsigned n;
    byte *opf=extract(a,find(a,a->name),1024*1024,&n);
    if(!opf)return false;
    char *slash=strrchr(a->name,'/');
    if(slash)memcpy(a->base,a->name,(size_t)(slash-a->name)+1);
    xml_t x={opf,n,0,false};
    bool manifest=false,spine=false;
    int meta=0;
    unsigned entries=0,chapters=0,group=0,raw=0;
    slice_t nav={0},ncx={0};
    slice_t cover_id={0},cover_path={0},guide={0},by_name={0};
    tag_t t;
    while(!b->error && next_tag(&x,&t)){
        if(t.text.n){
            if(meta==1)metadata(b->out->title,sizeof b->out->title,t.text);
            if(meta==2)metadata(b->out->author,sizeof b->out->author,t.text);
            continue;
        }
        meta=0;
        if(tag_is(t.name,"manifest")){manifest=!t.end;continue;}
        if(tag_is(t.name,"spine")){
            spine=!t.end;
            if(spine && b->window && !b->preview && !b->out->link_count){
                read_nav(a,nav,false);
                if(!b->out->link_count)read_nav(a,ncx,true);
            }
            continue;
        }
        if(t.end)continue;
        if(tag_is(t.name,"title"))meta=1;
        else if(tag_is(t.name,"creator"))meta=2;
        else if(tag_is(t.name,"meta") && tag_is(attribute(t,"name"),"cover"))cover_id=attribute(t,"content");
        else if(tag_is(t.name,"reference") && token(attribute(t,"type"),"cover"))
            guide=attribute(t,"href");
        else if(manifest && tag_is(t.name,"item")){
            if(++entries>ITEM_SLOTS-1){fail(b,DOC_LIMIT);break;}
            slice_t id=attribute(t,"id"),href=attribute(t,"href"),type=attribute(t,"media-type");
            if(!id.n || id.n>512 || !href.n){fail(b,DOC_DAMAGED);break;}
            item_t *item=slot(items,id);
            if(item->id.n){fail(b,DOC_DAMAGED);break;}
            item->id=id;
            item->href=href;
            if(token(attribute(t,"properties"),"nav"))nav=href;
            if(tag_is(type,"application/x-dtbncx+xml"))ncx=href;
            item->picture=type.n>=6 && !memcmp(type.p,"image/",6);
            item->svg=tag_is(type,"image/svg+xml");
            if(token(attribute(t,"properties"),"cover-image"))cover_path=href;
            if(item->picture && !by_name.n && (tag_is(id,"cover") || cover_filename(href)))by_name=href;
        }else if(spine && tag_is(t.name,"itemref")){
            if(tag_is(attribute(t,"linear"),"no"))continue;
            if(++chapters>SPINE_LIMIT){fail(b,DOC_LIMIT);break;}
            slice_t ref=attribute(t,"idref");
            if(!ref.n){fail(b,DOC_DAMAGED);break;}
            if(b->preview){
                if(!slot(items,ref)->href.n){fail(b,DOC_DAMAGED);break;}
            }else if(b->window){
                /* Plan groups from validated central directory sizes. Do not
                 * allocate or inflate any previous/following chapter. */
                item_t item=*slot(items,ref);
                if(!item.href.n || !resolve(a,item.href)){fail(b,DOC_DAMAGED);break;}
                if(item.picture || item.svg)continue;
                const byte *rec=find(a,a->name);
                if(!rec){fail(b,DOC_DAMAGED);break;}
                unsigned bytes=le32(rec+24);
                if(raw && (raw>=DOC_SLICE || bytes>DOC_SLICE-raw)){++group;raw=0;}
                raw=bytes>DOC_SLICE?DOC_SLICE:raw+bytes;
                b->window->count=group+1;
                assign_member(a,rec,group);
                b->window->identity=crc32(b->window->identity,rec+16,12);
                if(group==b->window->index && !chapter(a,item))break;
            }else if(!chapter(a,*slot(items,ref)))break;
        }
    }
    if(x.bad || !chapters)fail(b,DOC_DAMAGED);
    if(b->window && !b->error){
        unsigned used=0;
        document_t *d=b->out;
        for(unsigned i=0;i<d->link_count;i++){
            if(d->links[i].part==UINT16_MAX)continue;
            if(i!=used)d->links[used]=d->links[i];
            used++;
        }
        d->link_count=used;
    }
    if(!b->error && (!b->window || (!b->window->index && !b->window->skip_cover)) &&
       (b->preview || b->out->length)){
        slice_t paths[]={cover_path,cover_id.n?slot(items,cover_id)->href:(slice_t){0},guide,by_name};
        for(unsigned i=0;i<4 && !b->out->cover && !b->error;i++){
            if(!paths[i].n)continue;
            bool seen=false;
            for(unsigned j=0;j<i;j++)if(same(paths[i],paths[j]))seen=true;
            if(!seen && resolve(a,paths[i]))jacket(a,find(a,a->name),true);
        }
    }
    doc_free(opf);
    return !b->error;
}
static bool word_document(archive_t *a)
{
    unsigned n;
    byte *p=extract(a,find(a,"word/document.xml"),DOC_MAX_TEXT,&n);
    if(!p)return false;
    bool ok=markup(a->b,p,n,DOC_DOCX);
    doc_free(p);
    return ok;
}
bool read_package(builder_t *b,doc_kind_t mode)
{
    archive_t *a=(archive_t *)allocate(b,sizeof *a);
    if(!a)return false;
    memset(a,0,sizeof *a);
    a->b=b;
    a->budget=24u*1024*1024;
    bool ok=directory(a);
    if(ok && mode==DOC_DOCX){
        ok=b->preview?find(a,"word/document.xml")!=NULL:word_document(a);
        if(ok)word_metadata(a);
        if(ok && !b->error && (!b->window || !b->window->skip_cover)){
            jacket(a,find(a,"docProps/thumbnail.jpeg"),false);
            jacket(a,find(a,"docProps/thumbnail.jpg"),false);
            jacket(a,find(a,"docProps/thumbnail.png"),false);
        }
    }
    else if(ok){
        item_t *items=(item_t *)allocate(b,ITEM_SLOTS*sizeof *items);
        if(items){
            memset(items,0,ITEM_SLOTS*sizeof *items);
            ok=epub(a,items);
            doc_free(items);
        }else ok=false;
    }
    if(a->index)doc_free(a->index);
    if(a->dir)doc_free(a->dir);
    doc_free(a);
    return ok;
}
