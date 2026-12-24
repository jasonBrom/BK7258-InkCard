/* Format dispatch, bounded output, and text encodings shared by the reader. */
#include "internal.h"
#include "ink_gbk.inc"

static const char *const labels[]={"","TXT","MD","HTML","FB2","DOCX","EPUB","MOBI","AZW","AZW3","PDB"};
const char *doc_label(doc_kind_t kind)
{
    return (unsigned)kind < sizeof labels/sizeof *labels ? labels[kind] : "";
}
doc_kind_t doc_format(const char *name)
{
    const char *dot=name?strrchr(name,'.'):NULL;
    if(!dot || dot==name || !dot[1])return DOC_NONE;
    slice_t ext={(const byte*)dot+1,(unsigned)strlen(dot+1)};
    static const struct {const char *ext;doc_kind_t type;} kinds[]={
        {"txt",DOC_TXT},{"md",DOC_MD},{"markdown",DOC_MD},{"htm",DOC_HTML},
        {"html",DOC_HTML},{"xhtml",DOC_HTML},{"fb2",DOC_FB2},{"docx",DOC_DOCX},
        {"epub",DOC_EPUB},{"mobi",DOC_MOBI},{"azw",DOC_AZW},{"azw3",DOC_AZW3},
        {"prc",DOC_MOBI},{"pdb",DOC_PDB}
    };
    for(unsigned i=0;i<sizeof kinds/sizeof *kinds;i++)
        if(tag_is(ext,kinds[i].ext))return kinds[i].type;
    /* R0.13 falls back to an 8.3 alias for non-OEM long names. The
     * actual payload is still checked before any text is displayed. */
    if(strchr(name,'~')){
        if(tag_is(ext,"epu"))return DOC_EPUB;
        if(tag_is(ext,"mob"))return DOC_MOBI;
        if(tag_is(ext,"xht"))return DOC_HTML;
        if(tag_is(ext,"mar"))return DOC_MD;
    }
    return DOC_NONE;
}
const char *doc_message(doc_result_t code)
{
    static const char *const messages[]={
        NULL,"书籍读取失败","阅读内存不足","超过阅读上限","书籍结构有误","加密书籍无法打开",
        "不支持此压缩方式","文字编码不支持","没有可读正文","不支持此格式"
    };
    return (unsigned)code<sizeof messages/sizeof *messages?messages[code]:"书籍读取失败";
}
void doc_release(document_t *doc)
{
    if(doc->text)doc_free(doc->text);
    if(doc->links)doc_free(doc->links);
    if(doc->cover)doc_free(doc->cover);
    memset(doc,0,sizeof *doc);
}
bool fetch(builder_t *b,unsigned at,void *dst,unsigned n)
{
    if(b->error)return false;
    if(!fits(at,n,b->src->size))return fail(b,DOC_DAMAGED);
    if(b->preview){
        if(doc_stopped(b->stop))return fail(b,DOC_IO);
        if(n>b->preview_left)return fail(b,DOC_LIMIT);
        b->preview_left-=n;
    }
    /* Split a stored ZIP member too. DEFLATE already refills in chunks. */
    while(b->stop && n>16384u){
        if(!b->src->read(b->src->file,at,dst,16384u) || doc_stopped(b->stop))return fail(b,DOC_IO);
        dst=(byte *)dst+16384u;at+=16384u;n-=16384u;
    }
    if(n && !b->src->read(b->src->file,at,dst,n))return fail(b,DOC_IO);
    return true;
}
byte *allocate(builder_t *b,unsigned n)
{
    if(b->error)return NULL;
    byte *p=doc_malloc(n?n:1);
    if(!p)fail(b,DOC_NOMEM);
    return p;
}
bool extend_text(builder_t *b,const void *p,unsigned n)
{
    if(b->error)return false;
    document_t *d=b->out;
    if(n>DOC_MAX_TEXT-d->length)return fail(b,DOC_LIMIT);
    if(d->length+n>b->capacity){
        unsigned cap=b->capacity?b->capacity:8192;
        while(cap<d->length+n)cap*=2;
        byte *next=d->text?doc_realloc(d->text,cap+1u):doc_malloc(cap+1u);
        if(!next)return fail(b,DOC_NOMEM);
        d->text=next;
        b->capacity=cap;
    }
    if(n){
        memcpy(d->text+d->length,p,n);
        d->length+=n;
        d->text[d->length]=0;
    }
    return true;
}
doc_link_t *doc_new_link(builder_t *b)
{
    document_t *d=b->out;
    if(b->preview || d->link_cut)return NULL;
    if(d->link_count>=DOC_LINK_MAX){d->link_cut=true;return NULL;}
    if(!(d->link_count%16u)){
        void *next=doc_realloc(d->links,(d->link_count+16u)*sizeof(doc_link_t));
        if(!next){d->link_cut=true;return NULL;}
        d->links=next;
    }
    doc_link_t *entry=d->links+d->link_count++;
    memset(entry,0,sizeof *entry);
    entry->part=UINT16_MAX;entry->offset=UINT32_MAX;
    return entry;
}
void paragraph(builder_t *b)
{
    document_t *d=b->out;
    b->pending_space=b->heading=false;
    if(d->length && d->text[d->length-1]!='\n')extend_text(b,"\n",1);
}
bool valid_utf8(const byte *p,unsigned n)
{
    for(unsigned i=0;i<n;){
        unsigned c=p[i++];
        if(c<128){if(!c)return false;continue;}
        if(c<0xc2 || c>=0xf5)return false;
        unsigned more=c<0xe0?1u:c<0xf0?2u:3u;
        if(n-i<more || (c==0xe0 && p[i]<0xa0) || (c==0xed && p[i]>0x9f) ||
           (c==0xf0 && p[i]<0x90) || (c==0xf4 && p[i]>0x8f))return false;
        while(more--)if((p[i++]&0xc0)!=0x80)return false;
    }
    return true;
}
unsigned encode_utf8(byte *dst,uint32_t cp)
{
    if(cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff) || !cp)return 0;
    if(cp<0x80){*dst=(byte)cp;return 1;}
    unsigned n=cp<0x800?2u:cp<0x10000?3u:4u;
    for(unsigned i=n-1;i;i--){dst[i]=(byte)(0x80|(cp&63));cp>>=6;}
    dst[0]=(byte)((n==2?0xc0:n==3?0xe0:0xf0)|cp);
    return n;
}

static bool convert(builder_t *b,slice_t src,unsigned cp)
{
    static const uint16_t c1[]={
        0x20ac,0,0x201a,0x0192,0x201e,0x2026,0x2020,0x2021,0x02c6,0x2030,0x0160,0x2039,0x0152,0,0x017d,0,
        0,0x2018,0x2019,0x201c,0x201d,0x2022,0x2013,0x2014,0x02dc,0x2122,0x0161,0x203a,0x0153,0,0x017e,0x0178
    };
    byte chunk[516];
    unsigned pos=0;
    for(unsigned i=0;i<src.n;){
        uint32_t c;
        if(cp==1200 || cp==1201){
            if(src.n-i<2)return fail(b,DOC_ENCODING);
            c=cp==1200?le16(src.p+i):be16(src.p+i);
            i+=2;
            if(c>=0xd800 && c<=0xdbff){
                if(src.n-i<2)return fail(b,DOC_ENCODING);
                unsigned low=cp==1200?le16(src.p+i):be16(src.p+i);
                if(low<0xdc00 || low>0xdfff)return fail(b,DOC_ENCODING);
                c=0x10000+((c-0xd800)<<10)+(low-0xdc00);
                i+=2;
            }
        }else{
            c=src.p[i++];
            if(cp==1252){
                if(c>=128 && c<160)c=c1[c-128];
            }else if(c==128)c=0x20ac;
            else if(c>128){
                if(c>254 || i==src.n)return fail(b,DOC_ENCODING);
                unsigned low=src.p[i++];
                if(low<64 || low>254 || low==127)return fail(b,DOC_ENCODING);
                c=ink_gbk[(c-129)*190+low-64-(low>127)];
            }
        }
        if(!c && i==src.n)break;
        if(c==12)c='\n';
        unsigned written=encode_utf8(chunk+pos,c);
        if(!written)return fail(b,DOC_ENCODING);
        pos+=written;
        if(pos>=512){
            if(!extend_text(b,chunk,pos))return false;
            pos=0;
        }
    }
    return extend_text(b,chunk,pos);
}
bool legacy_text(builder_t *b,slice_t raw,bool html,unsigned cp)
{
    if(!html)return convert(b,raw,cp);
    document_t tmp={0};
    builder_t other={.out=&tmp};
    bool ok=convert(&other,raw,cp);
    if(!ok)fail(b,other.error);
    else ok=markup(b,tmp.text,tmp.length,DOC_HTML);
    doc_release(&tmp);
    return ok;
}
bool plain(builder_t *b,const byte *p,unsigned n)
{
    return extend_text(b,p,n);
}
static bool read_loose(builder_t *b,doc_kind_t type)
{
    unsigned size=b->src->size;
    if(size>DOC_MAX_TEXT)return fail(b,DOC_LIMIT);
    byte *p=allocate(b,size+1u);
    if(!p)return false;
    bool ok=fetch(b,0,p,size);
    p[size]=0;
    if(ok){
        unsigned cp=0,offset=0;
        if(size>=2 && (le16(p)==0xfeff || be16(p)==0xfeff)){
            cp=le16(p)==0xfeff?1200u:1201u;
            offset=2;
        }else if(size>=3 && !memcmp(p,"\xef\xbb\xbf",3)){
            offset=3;
            if(!valid_utf8(p+3,size-3))ok=fail(b,DOC_ENCODING);
        }else if(!valid_utf8(p,size))cp=936;
        if(ok && cp){
            slice_t src={p+offset,size-offset};
            if(type==DOC_FB2){
                document_t tmp={0};
                builder_t other={.out=&tmp};
                if(!convert(&other,src,cp))ok=fail(b,other.error);
                else ok=markup(b,tmp.text,tmp.length,type);
                doc_release(&tmp);
            }else ok=legacy_text(b,src,type==DOC_HTML,cp);
        }else if(ok && (type==DOC_HTML || type==DOC_FB2))ok=markup(b,p+offset,size-offset,type);
        else if(ok){
            b->out->text=p;
            b->out->length=size;
            b->capacity=size;
            return true;
        }
    }
    doc_free(p);
    return ok;
}
doc_result_t doc_preview(const doc_source_t *src,doc_kind_t format,document_t *out)
{
    return doc_preview_until(src,format,out,NULL);
}
doc_result_t doc_preview_until(const doc_source_t *src,doc_kind_t format,document_t *out,doc_stop_t *stop)
{
    memset(out,0,sizeof *out);
    if(!src || !src->read)return DOC_IO;
    if(!src->size)return DOC_EMPTY;
    if(src->size>DOC_MAX_SOURCE)return DOC_LIMIT;
    builder_t b={.src=src,.out=out,.preview=true,.preview_left=3u*1024*1024,.stop=stop};
    bool ok;
    switch(format){
    case DOC_EPUB:case DOC_DOCX:ok=read_package(&b,format);break;
    case DOC_AZW:case DOC_AZW3:case DOC_MOBI:ok=read_kindle(&b);break;
    default:return DOC_UNSUPPORTED;
    }
    if(stop && stop->stopped)b.error=DOC_IO;
    if(!ok && !b.error)b.error=DOC_DAMAGED;
    if(b.error)doc_release(out);
    return b.error;
}
/* Adjacent windows compute the same cut independently, even for CRLF
 * or a very long paragraph straddling a four-byte UTF-8 scalar. */
static bool cut(builder_t *b,unsigned at,unsigned *position)
{
    if(!at || at>=b->src->size){*position=at?b->src->size:0;return true;}
    unsigned left=b->src->size-at;
    byte buf[513];
    unsigned n=left>512?512:left;
    if(!fetch(b,at-1,buf,n+1))return false;
    unsigned i=0;
    while(i<n && (buf[1+i]&0xc0)==0x80)i++;
    if(i>3)return fail(b,DOC_ENCODING);
    if(buf[i]=='\r' && i<n && buf[i+1]=='\n')++i;
    if(buf[i]!='\n' && buf[i]!='\r')
        for(unsigned j=i+1;j<=n && j<left;j++)
            if(buf[j]=='\n'){i=j;break;}
    *position=at+i;
    return true;
}
static bool loose_window(builder_t *b,doc_kind_t format)
{
    unsigned n=b->src->size,lo,hi;
    doc_window_t *w=b->window;
    w->count=(n+DOC_SLICE-1u)/DOC_SLICE;
    if(w->index>=w->count)return fail(b,DOC_LIMIT);
    unsigned start=w->index*DOC_SLICE;
    if(!cut(b,start,&lo) || !cut(b,start+DOC_SLICE,&hi))return false;
    if(lo>=hi)return fail(b,DOC_EMPTY);
    byte *buf=allocate(b,hi-lo+1u);
    if(!buf)return false;
    if(!fetch(b,lo,buf,hi-lo)){doc_free(buf);return false;}
    if(!valid_utf8(buf,hi-lo)){
        doc_free(buf);
        if(!start && n<=DOC_MAX_TEXT){w->count=1;return read_loose(b,format);}
        return fail(b,DOC_ENCODING);
    }
    buf[hi-lo]=0;
    b->out->text=buf;b->out->length=hi-lo;
    /* A bounded identity probe also covers directly copied files whose
     * FAT timestamp has not changed. Never read the entire text at open. */
    byte head[512];
    for(unsigned k=0;k<3;k++){
        if(!fetch(b,k==0?0:k==1?n/2:n-sizeof head,head,sizeof head))return false;
        for(unsigned j=0;j<sizeof head;j++)w->identity=(w->identity^head[j])*16777619u;
    }
    return true;
}
doc_result_t doc_window(const doc_source_t *src,doc_kind_t format,doc_window_t *part,document_t *out)
{
    memset(out,0,sizeof *out);
    if(!src || !src->read)return DOC_IO;
    if(!src->size)return DOC_EMPTY;
    if(src->size>DOC_MAX_SOURCE)return DOC_LIMIT;
    if(part){
        part->identity=src->size^0x574e4431u;part->count=1;
        if(part->index>=4096)return DOC_LIMIT;
    }
    builder_t b={.src=src,.out=out,.window=part};
    bool ok=false;
    switch(format){
    case DOC_EPUB:case DOC_DOCX: ok=read_package(&b,format);break;
    case DOC_AZW:case DOC_AZW3:case DOC_MOBI:case DOC_PDB: ok=read_kindle(&b);break;
    case DOC_TXT:case DOC_MD:
        ok=part && src->size>DOC_SLICE?loose_window(&b,format):read_loose(&b,format);break;
    case DOC_HTML:case DOC_FB2:ok=read_loose(&b,format);break;
    default:return DOC_UNSUPPORTED;
    }
    if(!ok && !b.error)b.error=DOC_DAMAGED;
    if(!b.error && !out->length)b.error=DOC_EMPTY;
    if(!b.error && !valid_utf8(out->text,out->length))b.error=DOC_ENCODING;
    if(!b.error && format!=DOC_EPUB && out->link_count &&
       out->links[out->link_count-1].offset>=out->length)--out->link_count;
    if(b.error)doc_release(out);
    return b.error;
}

doc_result_t doc_read(const doc_source_t *src,doc_kind_t format,document_t *out)
{
    return doc_window(src,format,NULL,out);
}
